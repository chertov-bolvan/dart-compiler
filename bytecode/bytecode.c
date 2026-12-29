#include "bytecode.h"


void compileProgram(SemanticProgram* semanticProgram) {
    Map* classes = &semanticProgram->classes;

    for (size_t i = 0; i < mapSize(classes); i++) {
        compileClass(mapValueAt(classes, i));
    }
}

void compileClass(SemanticClass* semanticClass) {
    char* className = semanticClass->classJvmName;
    ClassDeclNode* classDecl = semanticClass->classDecl;

    size_t fileNameSize = strlen(className) + sizeof(".class");
    char* fileName = malloc(fileNameSize);

    snprintf(fileName, fileNameSize, "%s.class", className);

    FILE* file = fopen(fileName, "wb");
    if (file == NULL) {
        free(fileName);
        return;
    }

    appendFourByte_BC(file, 0xCAFEBABE);
    appendTwoByte_BC(file, MINOR_VERSION);
    appendTwoByte_BC(file, MAJOR_VERSION);

    writeConstantPool(file, semanticClass->constantsTable);

    appendTwoByte_BC(file, ACC_PUBLIC | ACC_SUPER);
    appendTwoByte_BC(file, 2); // этот класс
    appendTwoByte_BC(file, 4); // родительский класс
    appendTwoByte_BC(file, 0); // кол-во интерфейсов

    // поля
    Map* fields = &semanticClass->fields;
    size_t fieldsCount = mapSize(fields);
    appendTwoByte_BC(file, fieldsCount);
    for (size_t i = 0; i < fieldsCount; i++) 
        compileField(file, mapValueAt(fields, i));

    // методы
    Map* methods = &semanticClass->methods;
    size_t methodsCount = mapSize(methods);
    appendTwoByte_BC(file, methodsCount);
    for (size_t i = 0; i < methodsCount; i++) 
        compileMethod(file, mapValueAt(methods, i));

    appendTwoByte_BC(file, 0); // кол-во атрибутов

    fclose(file);
}

void compileField(FILE* file, SemanticVar* semanticVar) {
    uint16_t flag = ACC_PUBLIC;

    if (semanticVar->isStatic)
        flag |= ACC_STATIC;

    if (semanticVar->modifier == FinalModifier || semanticVar->modifier == ConstModifier)
        flag |= ACC_FINAL;

    appendTwoByte_BC(file, flag);
    appendTwoByte_BC(file, semanticVar->nameConstNum);
    appendTwoByte_BC(file, semanticVar->descriptorConstNum);
    appendTwoByte_BC(file, 0); // кол-во атрибутов

}

void compileMethod(FILE* file, SemanticFunc* semanticFunc) {
    uint16_t flag = ACC_PUBLIC;

    if (semanticFunc->isStatic)
        flag |= ACC_STATIC;

    appendTwoByte_BC(file, flag);
    appendTwoByte_BC(file, semanticFunc->nameConstNum);
    appendTwoByte_BC(file, semanticFunc->descriptorConstNum);
    appendTwoByte_BC(file, 1);

    compileMethodBody(file, semanticFunc);
}

void compileMethodBody(FILE* file, SemanticFunc* semanticFunc) {
    Bytes code = {0};
    buildMethodBody(&code, semanticFunc);

    Bytes attribute = {0};

    appendTwoByte_B(&attribute, 1000);
    appendTwoByte_B(&attribute, semanticFunc->maxLocals);
    appendFourByte_B(&attribute, (uint32_t)size_B(code));
    append_B(&attribute, &code);
    appendTwoByte_B(&attribute, 0);
    appendTwoByte_B(&attribute, 0);

    appendTwoByte_BC(file, semanticFunc->owner->codeNameConstNum);
    appendFourByte_BC(file, (uint32_t)size_B(attribute));
    write_B(attribute, file);

    arrfree(code.values);
    arrfree(attribute.values);
}

void compileStmnt(Bytes* bytes, StmtNode* stmnt, SemanticFunc* semanticFunc) {
    if (stmnt == NULL || stmnt->type == EmptyType)
        return;

    if (stmnt->type == ReturnType) {
        ExprNode* expr = stmnt->exprNode;

        if (expr != NULL)
            compileExpr(bytes, expr);

        if (semanticFunc->returnType->type == SemanticTypeVoid) {
            if (expr != NULL && expr->semanticType->type != SemanticTypeVoid)
                pop_J(bytes);

            return_J(bytes);
        }
        else {
            if (expr == NULL)
                aconst_null_J(bytes);
                
            areturn_J(bytes);
        }
    }
    else if (stmnt->type == ExprType) {
        ExprNode* expr = stmnt->exprNode;

        compileExpr(bytes, expr);
        
        if (expr->semanticType->type != SemanticTypeVoid)
            pop_J(bytes);
    }
    else if (stmnt->type == IfType) {
        Bytes trueCode = {0};
        Bytes falseCode = {0};

        StmtNode* currentStmnt = stmnt->trueBranch;
        while (currentStmnt != NULL) {
            compileStmnt(&trueCode, currentStmnt, semanticFunc);
            currentStmnt = currentStmnt->next;
        }

        currentStmnt = stmnt->falseBranch;
        while (currentStmnt != NULL) {
            compileStmnt(&falseCode, currentStmnt, semanticFunc);
            currentStmnt = currentStmnt->next;
        }

        int falseSize = size_B(falseCode);
        int falseOffset = 3 + size_B(trueCode) + (falseSize != 0 ? 3 : 0);
        int endOffset = 3 + falseSize;

        compileExpr(bytes, stmnt->exprNode);
        invokevirtual_J(bytes, stmnt->conditionMethodConstNum);
        ifeq_J(bytes, falseOffset);
        append_B(bytes, &trueCode);
        
        if (falseSize != 0) {
            goto_J(bytes, endOffset);
            append_B(bytes, &falseCode);
        }
        
        arrfree(trueCode.values);
        arrfree(falseCode.values);
    }
    else if (stmnt->type == WhileType) {
        Bytes conditionCode = {0};
        Bytes bodyCode = {0};

        compileExpr(&conditionCode, stmnt->exprNode);
        invokevirtual_J(&conditionCode, stmnt->conditionMethodConstNum);

        StmtNode* currentStmnt = stmnt->body;
        while (currentStmnt != NULL) {
            compileStmnt(&bodyCode, currentStmnt, semanticFunc);
            currentStmnt = currentStmnt->next;
        }

        goto_J(&bodyCode, -(size_B(conditionCode) + 3 + size_B(bodyCode)));

        append_B(bytes, &conditionCode);
        ifeq_J(bytes, 3 + size_B(bodyCode));
        append_B(bytes, &bodyCode);

        arrfree(conditionCode.values);
        arrfree(bodyCode.values);
    }
    else if (stmnt->type == DoWhileType) {
        int loopStart = size_B(*bytes);

        for (StmtNode* currentStmt = stmnt->body; currentStmt != NULL; currentStmt = currentStmt->next)
            compileStmnt(bytes, currentStmt, semanticFunc);

        compileExpr(bytes, stmnt->exprNode);
        invokevirtual_J(bytes, stmnt->conditionMethodConstNum);

        ifne_J(bytes, loopStart - size_B(*bytes));
    }
    else if (stmnt->type == BlockType) {
        for (StmtNode* currentStmnt = stmnt->body; currentStmnt != NULL; currentStmnt = currentStmnt->next)
            compileStmnt(bytes, currentStmnt, semanticFunc);
    }
    else if (stmnt->type == VarDeclType) {
        for (VarDeclaratorNode* var = stmnt->varDeclNode->declarators; var != NULL; var = var->next) {
            if (var->init != NULL) 
                compileExpr(bytes, var->init);
            else 
                aconst_null_J(bytes);
            
            astore_J(bytes, var->local->jvmSlot);
        }
    }
}

void compileExpr(Bytes* bytes, ExprNode* expr) {
    if (expr->type == ThisType)
        aload_J(bytes, 0);
    else if (expr->type == NullType)
        aconst_null_J(bytes);
    else if (expr->type == IdType && expr->local != NULL)
        aload_J(bytes, expr->local->jvmSlot);
    else if ((expr->type == IdType || expr->type == AccessFieldType) && expr->semanticVar != NULL && expr->semanticVar->isStatic) {
        if (expr->constructConstNum != 0) {
            new_J(bytes, expr->classConstNum);
            dup_J(bytes);
        }

        getstatic_J(bytes, expr->fieldRefConstNum);

        if (expr->constructConstNum != 0)
            invokespecial_J(bytes, expr->constructConstNum);
        else if (expr->semanticType->type == SemanticTypeNull) {
            pop_J(bytes);
            aconst_null_J(bytes);
        }
    }
    else if ((expr->type == IdType || expr->type == AccessFieldType) && 
    ((expr->semanticAccessor != NULL && expr->semanticAccessor->type == SemanticGetter) ||
    (expr->semanticVar != NULL && expr->semanticVar->defaultGetter != NULL))) {

        if (expr->semanticAccessor != NULL && expr->semanticAccessor->isStatic)
            invokestatic_J(bytes, expr->methodConstNum);
        else {
            int isSuper = expr->type == AccessFieldType && expr->left->type == SuperType;

            if (expr->type == IdType || isSuper)
                aload_J(bytes, 0);
            else 
                compileExpr(bytes, expr->left);

            if (isSuper)
                invokespecial_J(bytes, expr->methodConstNum);
            else 
                invokevirtual_J(bytes, expr->methodConstNum);
        }

        if (expr->semanticType->type == SemanticTypeNull) {
            pop_J(bytes);
            aconst_null_J(bytes);
        }
        else if (expr->castConstNum != 0)
            checkcast_J(bytes, expr->castConstNum);
    }
    else if ((expr->type == FuncType || expr->type == MethodType) && expr->semanticCall != NULL && expr->semanticCall->target->isStatic && (expr->semanticCall->target->type == SemanticFunction || expr->semanticCall->target->type == SemanticMethod)) {
        for (ArgNode* arg = expr->args; arg != NULL; arg = arg->next)
            compileExpr(bytes, arg->value);

        invokestatic_J(bytes, expr->methodConstNum);

        if (expr->semanticType->type == SemanticTypeNull) {
            pop_J(bytes);
            aconst_null_J(bytes);
        }
    }
    else if ((expr->type == FuncType || expr->type == MethodType) && expr->semanticCall != NULL && expr->semanticCall->target->type == SemanticMethod && !expr->semanticCall->target->isStatic) {
        int isSuper = expr->type == MethodType && expr->left->type == SuperType;

        if (expr->type == FuncType || isSuper)
            aload_J(bytes, 0);
        else 
            compileExpr(bytes, expr->left);

        for (ArgNode* arg = expr->args; arg != NULL; arg = arg->next)
            compileExpr(bytes, arg->value);

        if (isSuper)
            invokespecial_J(bytes, expr->methodConstNum);
        else
            invokevirtual_J(bytes, expr->methodConstNum);

        if (expr->semanticType->type == SemanticTypeNull) {
            pop_J(bytes);
            aconst_null_J(bytes);
        }
        else if (expr->castConstNum != 0)
            checkcast_J(bytes, expr->castConstNum);
    }
    else if ((expr->type == FuncType || expr->type == MethodType || expr->type == NewClassType) && expr->semanticCall != NULL && expr->semanticCall->target->type == SemanticConstructor) {
        SemanticFunc* target = expr->semanticCall->target;

        new_J(bytes, expr->classConstNum);
        dup_J(bytes);

        for (ArgNode* arg = expr->args; arg != NULL; arg = arg->next)
            compileExpr(bytes, arg->value);
        
        for (int i = 0; i < target->jvmConstructorMarkers; i++)
            iconst_J(bytes, 0);

        invokespecial_J(bytes, expr->constructConstNum);
    }
    else if (expr->type == IntType || expr->type == DoubleType || expr->type == BoolType || expr->type == StringType) {
        new_J(bytes, expr->classConstNum);
        dup_J(bytes);

        if (expr->type == IntType || expr->type == DoubleType)
            ldc2_w_J(bytes, expr->valueConstNum);
        else if (expr->type == BoolType)
            iconst_J(bytes, expr->boolValue ? 1 : 0);
        else if (expr->valueConstNum <= UINT8_MAX)
            ldc_J(bytes, expr->valueConstNum);
        else 
            ldc_w_J(bytes, expr->valueConstNum);

        invokespecial_J(bytes, expr->constructConstNum);
    }
    else if (expr->type == ListLiteralType) {
        new_J(bytes, expr->classConstNum);
        dup_J(bytes);

        if (expr->castConstNum == 0)
            aconst_null_J(bytes);
        else
            ldc_w_J(bytes, expr->castConstNum);

        ldc_w_J(bytes, expr->valueConstNum);
        invokespecial_J(bytes, expr->constructConstNum);

        for (ExprNode * item = expr->left; item != NULL; item = item->next) {
            dup_J(bytes);
            compileExpr(bytes, item);
            invokevirtual_J(bytes, expr->methodConstNum);
        }
    }
    else if (expr->type == AccessArrElementType) {
        compileExpr(bytes, expr->left);
        compileExpr(bytes, expr->right);
        invokevirtual_J(bytes, expr->methodConstNum);

        if (expr->semanticType->type == SemanticTypeNull) {
            pop_J(bytes);
            aconst_null_J(bytes);
        }
        else if (expr->castConstNum != 0)
            checkcast_J(bytes, expr->castConstNum);
    }
    else if (expr->type == EqType && expr->left->type == AccessFieldType && expr->left->semanticAccessor != NULL && expr->left->semanticAccessor->type == SemanticSetter && expr->left->semanticAccessor->isStatic) {
        compileExpr(bytes, expr->right);

        dup_J(bytes);
        invokestatic_J(bytes, expr->methodConstNum);
    }
    else if (expr->type == EqType && expr->left->type == AccessFieldType && ((expr->left->semanticAccessor != NULL && expr->left->semanticAccessor->type == SemanticSetter && !expr->left->semanticAccessor->isStatic) || (expr->left->semanticVar != NULL && expr->left->semanticVar->defaultSetter != NULL))) {
        int isSuper = expr->left->left->type == SuperType;

        if (isSuper)
            aload_J(bytes, 0);
        else
            compileExpr(bytes, expr->left->left);

        compileExpr(bytes, expr->right);
        dup_x1_J(bytes);

        if (isSuper)
            invokespecial_J(bytes, expr->methodConstNum);
        else
            invokevirtual_J(bytes, expr->methodConstNum);
    }
    else if (expr->type == EqType && expr->left->type == AccessArrElementType) {
        ExprNode* target = expr->left;

        compileExpr(bytes, target->left);
        compileExpr(bytes, target->right);
        compileExpr(bytes, expr->right);

        dup_x2_J(bytes);
        invokevirtual_J(bytes, expr->methodConstNum);
    }
    else if (expr->type == EqType && expr->left->type == IdType && expr->left->local != NULL) {
        compileExpr(bytes, expr->right);
        dup_J(bytes);
        astore_J(bytes, expr->left->local->jvmSlot);
    }
    else if (expr->type == AddType || expr->type == MinusType || expr->type == MulType || expr->type == DivType || expr->type == IntDivType || expr->type == ModType || expr->type == UminusType) {
        if (expr->type != UminusType)
            compileExpr(bytes, expr->left);
        
        compileExpr(bytes, expr->right);
        invokevirtual_J(bytes, expr->methodConstNum);

        if (expr->castConstNum != 0)
            checkcast_J(bytes, expr->castConstNum);
    }
    else if (expr->type == EqType && (expr->left->type == IdType || expr->left->type == AccessFieldType) && expr->left->semanticVar != NULL && expr->left->semanticVar->isStatic) {
        compileExpr(bytes, expr->right);
        dup_J(bytes);
        putstatic_J(bytes, expr->left->fieldRefConstNum);
    }
    else if ((expr->type == AddAssignType || expr->type == SubAssignType || expr->type == MulAssignType || expr->type == DivAssignType || expr->type == IntDivAssignType || expr->type == ModAssignType) && expr->left->type == AccessArrElementType) {
        ExprNode* target = expr->left;

        compileExpr(bytes, target->left);
        compileExpr(bytes, target->right);

        dup2_J(bytes);
        invokevirtual_J(bytes, target->methodConstNum);
        
        if (target->castConstNum != 0)
            checkcast_J(bytes, target->castConstNum);

        compileExpr(bytes, expr->right);
        invokevirtual_J(bytes, expr->methodConstNum);

        if (expr->castConstNum != 0)
            checkcast_J(bytes, expr->castConstNum);

        dup_x2_J(bytes);
        invokevirtual_J(bytes, expr->setMethodConstNum);
    }
    else if ((expr->type == AddAssignType || expr->type == SubAssignType || expr->type == MulAssignType || expr->type == DivAssignType || expr->type == IntDivAssignType || expr->type == ModAssignType) && expr->left->type == IdType && expr->left->local != NULL) {
        compileExpr(bytes, expr->left);
        compileExpr(bytes, expr->right);
        invokevirtual_J(bytes, expr->methodConstNum);

        if (expr->castConstNum != 0)
            checkcast_J(bytes, expr->castConstNum);

        dup_J(bytes);
        astore_J(bytes, expr->left->local->jvmSlot);
    }
    else if (expr->type == IncPrefixType || expr->type == DecPrefixType || expr->type == IncPostfixType || expr->type == DecPostfixType) {
        int isPostfix = expr->type == IncPostfixType || expr->type == DecPostfixType;

        ExprNode* target = isPostfix ? expr->left : expr->right;

        if (target->type == IdType && target->local != NULL) {
            compileExpr(bytes, target);

            if (isPostfix)
                dup_J(bytes);

            new_J(bytes, expr->classConstNum);
            dup_J(bytes);
            ldc2_w_J(bytes, expr->valueConstNum);
            invokespecial_J(bytes, expr->constructConstNum);

            invokevirtual_J(bytes, expr->methodConstNum);

            if (expr->castConstNum != 0)
                checkcast_J(bytes, expr->castConstNum);

            if (!isPostfix)
                dup_J(bytes);

            astore_J(bytes, target->local->jvmSlot);
        }
        else if (target->type == AccessArrElementType) {
            compileExpr(bytes, target->left);
            compileExpr(bytes, target->right);

            dup2_J(bytes);
            invokevirtual_J(bytes, target->methodConstNum);

            if (target->castConstNum != 0)
                checkcast_J(bytes, target->castConstNum);

            if (isPostfix)
                dup_x2_J(bytes);

            new_J(bytes, expr->classConstNum);
            dup_J(bytes);
            ldc2_w_J(bytes, expr->valueConstNum);
            invokespecial_J(bytes, expr->constructConstNum);

            invokevirtual_J(bytes, expr->methodConstNum);

            if (!isPostfix) {
                if (expr->castConstNum != 0)
                    checkcast_J(bytes, expr->castConstNum);

                dup_x2_J(bytes);
            }

            invokevirtual_J(bytes, expr->setMethodConstNum);
        }
    }
    else if (expr->type == LessType || expr->type == GreaterType || expr->type == LEqType || expr->type == GEqType) {
        compileExpr(bytes, expr->left);
        compileExpr(bytes, expr->right);
        invokevirtual_J(bytes, expr->methodConstNum);
    }
    else if (expr->type == EqEqType || expr->type == NEqType) {
        compileExpr(bytes, expr->left);
        compileExpr(bytes, expr->right);
        invokestatic_J(bytes, expr->methodConstNum);
    }
    else if (expr->type == NotType) {
        compileExpr(bytes, expr->right);
        invokevirtual_J(bytes, expr->methodConstNum);
    }
    else if (expr->type == LogAndType || expr->type == LogOrType) {
        new_J(bytes, expr->classConstNum);
        dup_J(bytes);

        Bytes rightCode = {0};
        compileExpr(&rightCode, expr->right);
        invokevirtual_J(&rightCode, expr->methodConstNum);

        compileExpr(bytes, expr->left);
        invokevirtual_J(bytes, expr->methodConstNum);

        if (expr->type == LogAndType)
            ifne_J(bytes, 7);
        else
            ifeq_J(bytes, 7);

        iconst_J(bytes, expr->type == LogOrType ? 1 : 0);
        goto_J(bytes, 3 + size_B(rightCode));

        append_B(bytes, &rightCode);
        arrfree(rightCode.values);
        invokespecial_J(bytes, expr->constructConstNum);
    }
    else if (expr->type == TernaryOperatorType) {
        Bytes trueCode = {0};
        Bytes falseCode = {0};

        compileExpr(&trueCode, expr->center);
        compileExpr(&falseCode, expr->right);

        if (expr->semanticType->type == SemanticTypeVoid) {
            if (expr->center->semanticType->type != SemanticTypeVoid)
                pop_J(&trueCode);

            if (expr->right->semanticType->type != SemanticTypeVoid)
                pop_J(&falseCode);
        }

        compileExpr(bytes, expr->left);
        invokevirtual_J(bytes, expr->methodConstNum);

        ifeq_J(bytes, 3 + size_B(trueCode) + 3);

        append_B(bytes, &trueCode);
        goto_J(bytes, 3 + size_B(falseCode));

        append_B(bytes, &falseCode);

        arrfree(trueCode.values);
        arrfree(falseCode.values);
    }
    else if (expr->type == IsType || expr->type == NIsType || expr->type == AsType) {
        SemanticType* targetType = expr->typeNode->semanticType;

        if (targetType->type == SemanticTypeArray) {
            compileExpr(bytes, expr->left);

            if (expr->castConstNum == 0)
                aconst_null_J(bytes);
            else
                ldc_w_J(bytes, expr->castConstNum);

            ldc_w_J(bytes, expr->valueConstNum);
            invokestatic_J(bytes, expr->methodConstNum);
        }
        else if (expr->type == AsType) {
            compileExpr(bytes, expr->left);

            if (targetType->type == SemanticTypeNull) {
                invokestatic_J(bytes, expr->methodConstNum);
                pop_J(bytes);
                aconst_null_J(bytes);
            }
            else
                checkcast_J(bytes, expr->castConstNum);
        }
        else {
            new_J(bytes, expr->classConstNum);
            dup_J(bytes);
            compileExpr(bytes, expr->left);

            if (targetType->type == SemanticTypeNull) {
                ifnull_J(bytes, 7);
                iconst_J(bytes, 0);
                goto_J(bytes, 4);
                iconst_J(bytes, 1);
            }
            else if (strcmp(targetType->semanticClass->classJvmName, "dart_objects/DartObject") == 0) {
                pop_J(bytes);
                iconst_J(bytes, 1);
            }
            else
                instanceof_J(bytes, expr->castConstNum);

            invokespecial_J(bytes, expr->constructConstNum);

            if (expr->type == NIsType)
                invokevirtual_J(bytes, expr->methodConstNum);
        }
    }
}



void writeConstantPool(FILE* file, ConstantsTable* constantsTable) {
    int count = arrlen(constantsTable->values);

    appendTwoByte_BC(file, count + 1);

    for (int i = 0; i < count;) {
        JvmConstant* constant = &constantsTable->values[i];

        if (constant->type == UTF8)
            constUtf8(file, constant->utf8Value);
        else if (constant->type == INT)
            constBool(file, constant->boolValue);
        else if (constant->type == LONG)
            constLong(file, constant->longValue);
        else if (constant->type == DOUBLE)
            constDouble(file, constant->doubleValue);
        else if (constant->type == CLASS)
            constClass(file, constant->constNum1);
        else if (constant->type == STR)
            constStr(file, constant->constNum1);
        else if (constant->type == NT)
            constNt(file, constant->constNum1, constant->constNum2);
        else if (constant->type == FREF)
            constFref(file, constant->constNum1, constant->constNum2);
        else if (constant->type == MREF)
            constMref(file, constant->constNum1, constant->constNum2);

        if (constant->type == LONG || constant->type == DOUBLE)
            i+=2;
        else
            i++;
    }
}

void buildMethodBody(Bytes* bytes, SemanticFunc* semanticFunc) {
    StmtNode* body;

    if (semanticFunc->type == SemanticConstructor) {
        aload_J(bytes, 0);
        invokespecial_J(bytes, semanticFunc->parentConstructorConstNum);
        body = semanticFunc->constructor->body;
    }
    else 
        body = semanticFunc->func->body;
    
    StmtNode* stmt = NULL;
    if (body != NULL)
        stmt = body->body;

    while (stmt != NULL) {
        compileStmnt(bytes, stmt, semanticFunc);
        stmt = stmt->next;
    }

    if (semanticFunc->returnType->type == SemanticTypeVoid)
        return_J(bytes);
    else {
        aconst_null_J(bytes);
        areturn_J(bytes);
    }
}




// запись в файл строки в utf8
void constUtf8(FILE* file, char* str) {
    int lenStr = strlen(str);
    appendByte_BC(file, UTF8);
    appendTwoByte_BC(file, lenStr);

    for (int i = 0; i < lenStr; i++) {
        appendByte_BC(file, str[i]);
    }
}

// запись в файл 4-байтного числа в utf8
void constBool(FILE* file, int value) {
    appendByte_BC(file, INT);
    appendFourByte_BC(file, value);
}

// запись в файл 8-байтного числа в utf8
void constLong(FILE* file, uint64_t value) {
    appendByte_BC(file, LONG);
    appendEightByte_BC(file, value);
}

// запись в файл 8-байтного дробного числа
void constDouble(FILE* file, double value) {
    appendByte_BC(file, DOUBLE);

    uint64_t bits = 0;
    memcpy(&bits, &value, sizeof(double));

    appendEightByte_BC(file, bits);
}

// запись в файл ссылку на класс
void constClass(FILE* file, uint16_t classNameConstNum) {
    appendByte_BC(file, CLASS);
    appendTwoByte_BC(file, classNameConstNum);
}

// запись в файл ссылку на строку
void constStr(FILE* file, uint16_t strConstNum) {
    appendByte_BC(file, STR);
    appendTwoByte_BC(file, strConstNum);
}

// запись в файл ссылку на имя и декриптор
void constNt(FILE* file, uint16_t nameConstNum, uint16_t typeConstNum) {
    appendByte_BC(file, NT);
    appendTwoByte_BC(file, nameConstNum);
    appendTwoByte_BC(file, typeConstNum);
}

// запись в файл ссылку на поле класса через ссылки на класс и nt
void constFref(FILE* file, uint16_t classConstNum, uint16_t ntConstNum) {
    appendByte_BC(file, FREF);
    appendTwoByte_BC(file, classConstNum);
    appendTwoByte_BC(file, ntConstNum);
}

// запись в файл ссылку на метод класса через ссылки на класс и nt
void constMref(FILE* file, uint16_t classConstNum, uint16_t ntConstNum) {
    appendByte_BC(file, MREF);
    appendTwoByte_BC(file, classConstNum);
    appendTwoByte_BC(file, ntConstNum);
}



void iconst_J(Bytes* bytes, int8_t value) {
    if (value < -1 || value > 5)
    //    throw "The number must be between -1 and 5";
        return;

    appendByte_B(bytes, value+3);
}


void aconst_null_J(Bytes* bytes) {
    appendByte_B(bytes, 0x01);
}


void bipush_J(Bytes* bytes, int8_t value) {
    appendByte_B(bytes, 0x10);
    appendByte_B(bytes, value);
}

void sipush_J(Bytes* bytes, int16_t value) {
    appendByte_B(bytes, 0x11);
    appendTwoByte_B(bytes, value);
}


void ldc_J(Bytes* bytes, int8_t constNum) {
    appendByte_B(bytes, 0x12);
    appendByte_B(bytes, constNum);
}

void ldc_w_J(Bytes* bytes, int16_t constNum) {
    appendByte_B(bytes, 0x13);
    appendTwoByte_B(bytes, constNum);
}

void ldc2_w_J(Bytes* bytes, int16_t constNum) {
    appendByte_B(bytes, 0x14);
    appendTwoByte_B(bytes, constNum);
}


void iload_J(Bytes* bytes, int8_t localVarIndex) {
    appendByte_B(bytes, 0x15);
    appendByte_B(bytes, localVarIndex);
}

void aload_J(Bytes* bytes, int8_t localVarIndex) {
    appendByte_B(bytes, 0x19);
    appendByte_B(bytes, localVarIndex);
}


void istore_J(Bytes* bytes, int8_t localVarIndex) {
    appendByte_B(bytes, 0x36);
    appendByte_B(bytes, localVarIndex);
}

void astore_J(Bytes* bytes, int8_t localVarIndex) {
    appendByte_B(bytes, 0x3A);
    appendByte_B(bytes, localVarIndex);
}

// инкремент
void iinc_J(Bytes* bytes, uint8_t localVarIndex, int8_t value) {
    appendByte_B(bytes, 0x84);
    appendByte_B(bytes, localVarIndex);
    appendByte_B(bytes, value);
}


void pop_J(Bytes* bytes) {
    appendByte_B(bytes, 0x57);
}

void dup_J(Bytes* bytes) {
    appendByte_B(bytes, 0x59);
}

void dup2_J(Bytes* bytes) {
    appendByte_B(bytes, 0x5C);
}

// снимает с вершины стека содержащееся там значение. одно для long и double, два для остальных.
void pop2_J(Bytes* bytes) {
    appendByte_B(bytes, 0x58);
}

// дублирует верхнее значение со стека и вставляет ее на 2 значения глубже. Значение может быть любым кроме long и double.
void dup_x1_J(Bytes* bytes) {
    appendByte_B(bytes, 0x5A);
}

// дублирует верхнее значение со стека и вставляет ее на 3 значения глубже. Для long и double глубина будет 2.
void dup_x2_J(Bytes* bytes) {
    appendByte_B(bytes, 0x5B);
}

// меняет местами два верхних значений на стеке. Значение может быть любым кроме long и double.
void swap_J(Bytes* bytes) {
    appendByte_B(bytes, 0x5F);
}


void iadd_J(Bytes* bytes) {
    appendByte_B(bytes, 0x60);
}

void imul_J(Bytes* bytes) {
    appendByte_B(bytes, 0x68);
}

void isub_J(Bytes* bytes) {
    appendByte_B(bytes, 0x64);
}

void idiv_J(Bytes* bytes) {
    appendByte_B(bytes, 0x6C);
}


// преобразование данных
void i2l_J(Bytes* bytes) {
    appendByte_B(bytes, 0x85);
}

void i2d_J(Bytes* bytes) {
    appendByte_B(bytes, 0x87);
}


void if_icmpeq_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0x9F);
    appendTwoByte_B(bytes, shift);
}

void if_icmpne_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xA0);
    appendTwoByte_B(bytes, shift);
}

void if_icmplt_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xA1);
    appendTwoByte_B(bytes, shift);
}

void if_icmple_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xA4);
    appendTwoByte_B(bytes, shift);
}

void if_icmpgt_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xA3);
    appendTwoByte_B(bytes, shift);
}

void if_icmpge_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xA2);
    appendTwoByte_B(bytes, shift);
}


void ifeq_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0x99);
    appendTwoByte_B(bytes, shift);
}

void ifne_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0x9A);
    appendTwoByte_B(bytes, shift);
}

void iflt_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0x9B);
    appendTwoByte_B(bytes, shift);
}

void ifle_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0x9E);
    appendTwoByte_B(bytes, shift);
}

void ifgt_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0x9D);
    appendTwoByte_B(bytes, shift);
}

void ifge_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0x9C);
    appendTwoByte_B(bytes, shift);
}


void if_acmpeq_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xA5);
    appendTwoByte_B(bytes, shift);
}

void if_acmpne_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xA6);
    appendTwoByte_B(bytes, shift);
}


void goto_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xA7);
    appendTwoByte_B(bytes, shift);
}


// перейти, если это null
void ifnull_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xC6);
    appendTwoByte_B(bytes, shift);
}

void ifnonnull_J(Bytes* bytes, int16_t shift) {
    appendByte_B(bytes, 0xC7);
    appendTwoByte_B(bytes, shift);
}

// ничего не выполняет
void nop_J(Bytes* bytes) {
    appendByte_B(bytes, 0x00);
}


void anewarray_J(Bytes* bytes, int16_t classConstNum) {  // создать массив 
    appendByte_B(bytes, 0xBD);
    appendTwoByte_B(bytes, classConstNum);
}

void arraylength_J(Bytes* bytes) {   // длина массива 
    appendByte_B(bytes, 0xBE);
}

void aaload_J(Bytes* bytes) {        // получить ссылку на массив 
    appendByte_B(bytes, 0x32);
}

void aastore_J(Bytes* bytes) {       // записать ссылку на массив 
    appendByte_B(bytes, 0x53);
}



void new_J(Bytes* bytes, int16_t classConstNum) {
    appendByte_B(bytes, 0xBB);
    appendTwoByte_B(bytes, classConstNum);
}

void getfield_J(Bytes* bytes, int16_t constFrefNum) {
    appendByte_B(bytes, 0xB4);
    appendTwoByte_B(bytes, constFrefNum);
}

void putfield_J(Bytes* bytes, int16_t constFrefNum) {
    appendByte_B(bytes, 0xB5);
    appendTwoByte_B(bytes, constFrefNum);
}

// получить статическое поле класса и кладет его не стек
void getstatic_J(Bytes* bytes, int16_t constFrefNum) {
    appendByte_B(bytes, 0xB2);
    appendTwoByte_B(bytes, constFrefNum);
}

// записывает значение в статическое поле класса 
void putstatic_J(Bytes* bytes, int16_t constFrefNum) {
    appendByte_B(bytes, 0xB3);
    appendTwoByte_B(bytes, constFrefNum);
}

void instanceof_J(Bytes* bytes, int16_t classConstNum) {
    appendByte_B(bytes, 0xC1);
    appendTwoByte_B(bytes, classConstNum);
}

void checkcast_J(Bytes* bytes, int16_t classConstNum) {
    appendByte_B(bytes, 0xC0);
    appendTwoByte_B(bytes, classConstNum);
}


void invokevirtual_J(Bytes* bytes, int16_t constMrefNum) {
    appendByte_B(bytes, 0xB6);
    appendTwoByte_B(bytes, constMrefNum);
}

void invokespecial_J(Bytes* bytes, int16_t constMrefNum) {
    appendByte_B(bytes, 0xB7);
    appendTwoByte_B(bytes, constMrefNum);
}

void invokestatic_J(Bytes* bytes, int16_t constMrefNum) {
    appendByte_B(bytes, 0xB8);
    appendTwoByte_B(bytes, constMrefNum);
}

void ireturn_J(Bytes* bytes) {
    appendByte_B(bytes, 0xAC);
}
void areturn_J(Bytes* bytes) {
    appendByte_B(bytes, 0xB0);
}

void return_J(Bytes* bytes) {
    appendByte_B(bytes, 0xB1);
}


// записывает в файл 1 байт
void appendByte_BC(FILE* file, uint8_t value) {
    fprintf(file, "%c", value);
}

// записывает в файл 2 байта
void appendTwoByte_BC(FILE* file, uint16_t value) {
    uint8_t value1 = value;
    uint8_t value2 = (value >> 8);

    fprintf(file, "%c%c", value2, value1);
}

// записывает в файл 4 байта
void appendFourByte_BC(FILE* file, uint32_t value) {
    uint8_t value1 = value;
    uint8_t value2 = (value >> 8);
    uint8_t value3 = (value >> 16);
    uint8_t value4 = (value >> 24);

    fprintf(file, "%c%c%c%c", value4, value3, value2, value1);
}

// записывает в файл 8 байт
void appendEightByte_BC(FILE* file, uint64_t value) {
    uint8_t value1 = value;
    uint8_t value2 = (value >> 8);
    uint8_t value3 = (value >> 16);
    uint8_t value4 = (value >> 24);
    uint8_t value5 = (value >> 32);
    uint8_t value6 = (value >> 40);
    uint8_t value7 = (value >> 48);
    uint8_t value8 = (value >> 56);

    fprintf(file, "%c%c%c%c%c%c%c%c",
        value8, value7, value6, value5, value4, value3, value2, value1);
}




// возращает текущее кол-во байт в буфере
int size_B(Bytes bytes){
    return arrlen(bytes.values);
}

// добавляет 1 байт в буфер
void appendByte_B(Bytes* bytes, uint8_t value){
    arrput(bytes->values, value);
}

// добавляет 2 байта в буфер
void appendTwoByte_B(Bytes* bytes, uint16_t value) {
    uint8_t value1 = value;
    uint8_t value2 = (value >> 8);

    appendByte_B(bytes, value2);
    appendByte_B(bytes, value1);
}

// добавляет 4 байта в буфер
void appendFourByte_B(Bytes* bytes, uint32_t value) {
    for (int shift = 24; shift >= 0; shift-=8) 
        appendByte_B(bytes, (value >> shift));
}

// добавляет 8 байт в буфер
void appendEightByte_B(Bytes* bytes, uint64_t value) {
    for (int shift = 56; shift >= 0; shift-=8) 
        appendByte_B(bytes, (value >> shift));
}

// добавляет в конец все байты из bytes в this
void append_B(Bytes* this, Bytes* bytes) {
    for (int i = 0; i < arrlen(bytes->values); i++) {
        arrput(this->values, bytes->values[i]);
    }
}

// записывает в файл все байты из буфера
void write_B(Bytes bytes, FILE* file) {
    for (int i = 0; i < arrlen(bytes.values); i++) {
        fprintf(file, "%c", bytes.values[i]);
    }
}

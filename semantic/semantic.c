#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "stb_ds.h"
#include "semantic.h"

// ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ

ExprResult analyzeExpr(SemanticContext* context, ExprNode* expr, SemanticType* expectedType);
ExprResult analyzeIdentifier(SemanticContext* context, ExprNode* expr);
ExprResult analyzeFuncCall(SemanticContext* context, ExprNode* expr);
ExprResult analyzeNewExpr(SemanticContext* context, ExprNode* expr);
// SemanticVar* findInitializerField(SemanticContext* context, const char* name);
// int IsInitializerFieldInScope(SemanticContext* context, SemanticVar* field);
ExprResult analyzeMemberAccess(SemanticContext* context, ExprNode* expr, ClassMemberAccess access);
int isPrivateMemberName(const char* name);
int checkMemberAccess(SemanticClass* caller, SemanticClass* owner, const char* name);
ExprResult analyzeUpdateTarget(SemanticContext* context, ExprNode* target);
MemberSelection selectMember(MemberReceiver left, const char* name, ClassMemberAccess access);
int canUseThis(SemanticContext* context);
ExprResult analyzeSelectedMember(SemanticContext* context, MemberReceiver left, MemberSelection selection, ExprNode* expr, ClassMemberAccess access);
int tryAnalyzeLocalMember(SemanticContext* context, ExprNode* expr, ClassMemberAccess access, ExprResult* result);
int localMemberShadowsType(SemanticContext* context, const char* name);
int checkConstExpr(SemanticContext* context, ExprNode* expr, int inConstContext);
int compareNamedParams(const void* left, const void* right);


ExprResult resolveVariableType(SemanticContext* context, SemanticVar* semanticVar);
ExprState checkAssignable(SemanticContext* context, SemanticType* value, SemanticType* target);

void freeMapValues(Map* map);


const char* getCallJvmDescriptor(SemanticCall* call);



void duplicateDefinition(const char* id) {
    fprintf(stderr, "The name '%s' is already defined.\n", id);
}


int topLevelNameTaken(const SemanticProgram* semantic, const char* id) {
    return mapGet(&semantic->classes, id) != NULL 
    || mapGet(&semantic->functions, id) != NULL 
    || mapGet(&semantic->globalVars, id) != NULL;
}


int checkClassMemberName(const SemanticClass* semanticClass, const char* id, ClassMemberType memberType, int isStatic, VarDeclModifier modifier) {

    const char* className = semanticClass->classDecl->id;

    // ищем совпадение с именем класса
    if (!strcmp(id, className)) {
        if (memberType == MethodMemberType) {
            if (isStatic) {
                fputs("Constructors can't be static. Try removing the keyword 'static'.\n", stderr);
            }
            fputs("Constructors can't have a return type. Try removing the return type.\n", stderr);
        }
        else {
            fputs("A class member can't have the same name as the enclosing class. Try renaming the member.\n", stderr);
        }

        return 0;
    }

    // ищем совпадение обычного члена со статическим членом
    const SemanticVar* field = mapGet(&semanticClass->fields, id);
    const SemanticFunc* method = mapGet(&semanticClass->methods, id);
    const SemanticFunc* getter = mapGet(&semanticClass->getters, id);
    const SemanticFunc* setter = mapGet(&semanticClass->setters, id);

    if ((field && field->isStatic != isStatic) || 
    (method && method->isStatic != isStatic) || 
    (getter && getter->isStatic != isStatic) || 
    (setter && setter->isStatic != isStatic)) {
        // скорее всего потом еще допишу с проверкой того, у кого статик нашли, надо проверить как это в дарте выглядит
        fprintf(stderr, "Class '%s' can't define static member '%s' and have instance member '%s.%s' with the same name. Try renaming the member to a name that doesn't conflict.\n", className, id, className, id);

        return 0;
    }

    int hasDuplicate = 0;
    switch (memberType) {
        case FieldMemberType:
            hasDuplicate = field || method || getter || (setter && modifier == NoModifier); /*тут вообще сказка. Если поле не final, то у него создается неявный сеттер, поэтому конфликт имен есть. Если поле final, то сеттер не создается и конфликта нема. зато геттеры создаются в любом случае*/   /*а вообще еще const надо посмотреть, там другая ошибка, скорее всего лучше поставить modifier != FinalModifier*/
            break;
        case MethodMemberType:
            hasDuplicate = method || field || getter || setter;
            break;
        case GetterMemberType:
            hasDuplicate = getter || field || method; /*геттер и сеттер могут иметь одинаковые имена*/
            break; 
        case SetterMemberType:
            hasDuplicate = method || setter || (field && field->modifier == NoModifier); /*то же самое как с полем*/
            break;
        default:
           return 0; 
    }

    if (hasDuplicate) {
        duplicateDefinition(id);
        return 0;
    }
    
    return 1;
}


int checkNamedConstructorName(const SemanticClass* semanticClass, const char* constructorName) {
    const SemanticVar* field = mapGet(&semanticClass->fields, constructorName);
    const SemanticFunc* method = mapGet(&semanticClass->methods, constructorName);
    const SemanticFunc* getter = mapGet(&semanticClass->getters, constructorName);
    const SemanticFunc* setter = mapGet(&semanticClass->setters, constructorName);

    const char* type = NULL;
    if (field && field->isStatic) {
        type = "field";
    }
    else if (method && method->isStatic) {
        type = "method";
    }
    else if (getter && getter->isStatic) {
        type = "getter";
    }
    else if (setter && setter->isStatic) {
        type = "setter";
    }

    if (type) {
        fprintf(stderr, "'%s' can't be used to name both a constructor and a static %s in this class. Try renaming either the constructor or the %s.\n", constructorName, type, type);

        return 0;
    }

    return 1;
}


int registerField(SemanticClass* semanticClass, const ClassMemberNode* member) {
    if (member->varDeclNode == NULL) {
        return 0;
    }

    VarDeclNode* varDecl = member->varDeclNode;
    int success = 1;

    for (VarDeclaratorNode* varDeclarator = varDecl->declarators; varDeclarator != NULL; varDeclarator = varDeclarator->next) {
        if (!checkClassMemberName(semanticClass, varDeclarator->id, FieldMemberType, member->isStatic, varDecl->modifier)) {
            success = 0;
            continue;
        }

        SemanticVar* semanticVar = calloc(1, sizeof(SemanticVar));

        semanticVar->varDecl = varDeclarator;
        semanticVar->declType = varDecl->type;
        semanticVar->modifier = varDecl->modifier;
        semanticVar->owner = semanticClass;
        semanticVar->isStatic = member->isStatic;

        if (!mapInsert(&semanticClass->fields, varDeclarator->id, semanticVar)) {
            free(semanticVar);
            success = 0;
        }
    }

    return success;
}


int registerMethod(SemanticClass* semanticClass, const ClassMemberNode* member) {
    if (member->funcDeclNode == NULL) {
        return 0;
    }

    FuncDeclNode* funcDecl = member->funcDeclNode;

    if (isPrivateMemberName(funcDecl->id) && funcDecl->body == NULL) {
        fprintf(stderr, "The private member '%s' must have body.\n", funcDecl->id);

        return 0;
    }

    if (!checkClassMemberName(semanticClass, funcDecl->id, member->type, member->isStatic, NoModifier)) {
        return 0;
    }

    Map* mapToInsert = NULL;
    SemanticFuncType funcType;

    switch (member->type) {
        case MethodMemberType:
            mapToInsert = &semanticClass->methods;
            funcType = SemanticMethod;
            break;
        case GetterMemberType:
            mapToInsert = &semanticClass->getters;
            funcType = SemanticGetter;
            break;
        case SetterMemberType:
            mapToInsert = &semanticClass->setters;
            funcType = SemanticSetter;
            break;
        default:
            return 0;
    }

    SemanticFunc* semanticFunc = calloc(1, sizeof(SemanticFunc));

    semanticFunc->name = funcDecl->id;
    semanticFunc->type = funcType;
    semanticFunc->owner = semanticClass;
    semanticFunc->isStatic = member->isStatic;
    semanticFunc->func = funcDecl;

    if (!mapInsert(mapToInsert, funcDecl->id, semanticFunc)) {
        free(semanticFunc);
        return 0;
    }

    return 1;
}


int registerConstructor(SemanticClass* semanticClass, const ClassMemberNode* member) {
    if (member->constructorDeclNode == NULL) {
        return 0;
    }

    ConstructorDeclNode* constructorDecl = member->constructorDeclNode;

    if (strcmp(constructorDecl->id, semanticClass->classDecl->id) != 0) {
        fprintf(stderr, "The name of a constructor must match the name of the enclosing class.\n");

        return 0;
    }

    const char* constructorName = constructorDecl->constructorName;

    if (constructorName && mapGet(&semanticClass->namedConstructors, constructorName) != NULL) {
        fprintf(stderr, "The constructor with name '%s' is already defined. Try renaming one of the constructors.\n", constructorName);

        return 0;
    }

    if (!constructorName && semanticClass->unnamedConstructor != NULL) {
        fputs("The unnamed constructor is already defined. Try giving one of the constructors a name.\n", stderr);

        return 0;
    }

    SemanticFunc* semanticFunc = calloc(1, sizeof(SemanticFunc));

    semanticFunc->name = constructorName;
    semanticFunc->type = SemanticConstructor;
    semanticFunc->owner = semanticClass;
    semanticFunc->constructor = constructorDecl;

    if (constructorName) {
        if (!mapInsert(&semanticClass->namedConstructors, constructorName, semanticFunc)) {
            free(semanticFunc);
            return 0;
        }

        return checkNamedConstructorName(semanticClass, constructorName);
    }
    
    semanticClass->unnamedConstructor = semanticFunc;
    return 1;
}


int registerClass(SemanticProgram* semantic, ClassDeclNode* classDecl) {
    if (topLevelNameTaken(semantic, classDecl->id)) {
        duplicateDefinition(classDecl->id);
        return 0;
    }

    SemanticClass* semanticClass = calloc(1, sizeof(SemanticClass));

    semanticClass->classDecl = classDecl;
    semanticClass->className = classDecl->id;
    semanticClass->classJvmName = classDecl->id;
    semanticClass->instanceType = SemanticTypeClass;

    if (!mapInsert(&semantic->classes, classDecl->id, semanticClass)) {
        free(semanticClass);
        return 0;
    }

    int success = 1;

    for (ClassMemberNode* member = classDecl->classMembers; member != NULL; member = member->next) {
        if (member->type == FieldMemberType && !registerField(semanticClass, member)) {
            success = 0;
        }
        else if ((member->type == MethodMemberType || member->type == GetterMemberType || member->type == SetterMemberType) && !registerMethod(semanticClass, member)) {
            success = 0;
        }
    }

    for (ClassMemberNode* member = classDecl->classMembers; member != NULL; member = member->next) {
        if (member->type == ConstructorMemberType && !registerConstructor(semanticClass, member)) {
            success = 0;
        }
    }

    return success;
}


// ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ СТЕЙДЖ 2

SemanticType* getSemanticType(SemanticProgram* semantic, SemanticTypeEnum type, SemanticClass* semanticClass, SemanticType* arrayElementType) {

    for (SemanticType* semanticType = semantic->semanticTypes; semanticType != NULL; semanticType = semanticType->next) {
        if (semanticType->type == type && semanticType->semanticClass == semanticClass && semanticType->arrayElementType == arrayElementType) {
            return semanticType;
        }
    }

    SemanticType* newSemanticType = calloc(1, sizeof(SemanticType));

    newSemanticType->type = type;
    newSemanticType->semanticClass = semanticClass;
    newSemanticType->arrayElementType = arrayElementType;
    newSemanticType->next = semantic->semanticTypes;
    semantic->semanticTypes = newSemanticType;

    return newSemanticType;
}


SemanticType* resolveType(SemanticProgram* semantic, TypeNode* typeNode, int inList) {
    typeNode->semanticType = NULL;
    
    switch (typeNode->type) {
        case VoidTType:
            typeNode->semanticType = getSemanticType(semantic, SemanticTypeVoid, NULL, NULL);
            return typeNode->semanticType;

        case ListTType: {
            SemanticType* innerType = resolveType(semantic, typeNode->innerType, 1);

            if (!innerType) {
                return NULL;
            }

            SemanticClass* arrayClass = mapGet(&semantic->baseClasses, "List");

            typeNode->semanticType = getSemanticType(semantic, SemanticTypeArray, arrayClass, innerType);

            return typeNode->semanticType;
        }

        case IdTType: 
            break;

        default:
            return NULL;
    }

    const char* typeId = typeNode->id;
    SemanticClass* semanticClass = mapGet(&semantic->classes, typeId);

    int isAlreadyExists = (mapGet(&semantic->globalVars, typeId) != NULL || mapGet(&semantic->functions, typeId) != NULL) ? 1 : 0;

    if (!semanticClass && !isAlreadyExists) {
        semanticClass = mapGet(&semantic->baseClasses, typeId);
    } 

    if (semanticClass) {
        typeNode->semanticType = getSemanticType(semantic, semanticClass->instanceType, semanticClass, NULL);

        return typeNode->semanticType;
    }

    if (inList) {
        fprintf(stderr, "The name '%s' isn't a type, so it can't be used as a type argument. Try correcting the name to an existing type, or defining a type named '%s'.\n", typeId, typeId);
    }
    else if (isAlreadyExists) {
        fprintf(stderr, "%s isn't a type. Try correcting the name to match an existing type.\n", typeId);
    }
    else {
        fprintf(stderr, "Undefined class '%s'. Try changing the name to the name of an existing class, or creating a class with the name '%s'.\n", typeId, typeId);
    }

    return NULL;
}


SemanticType* resolveScopedType(SemanticContext* context, TypeNode* typeNode, int inList) {
    TypeNode* type = typeNode;

    while (type->type == ListTType)
        type = type->innerType;

    if (type->type == IdTType) {
        LocalDeclaration* local = findLocal(context, type->id);

        if (!checkLocalDeclared(local, type->id))
            return NULL;

        if (local != NULL || localMemberShadowsType(context, type->id)) {
            fprintf(stderr, "Local variable '%s' can't be referenced before it is declared.", type->id);

            return NULL;
        }
    }

    return resolveType(context->semantic, typeNode, inList);
}


int resolveFunctionSignature(SemanticProgram* semantic, SemanticFunc* semanticFunc) {
    const ParamNode* parameters;

    if (semanticFunc->type == SemanticConstructor) {
        parameters = semanticFunc->constructor->parameters;
        semanticFunc->returnType = getSemanticType(semantic, SemanticTypeVoid, NULL, NULL);
    }
    else {
        const FuncDeclNode* funcDecl = semanticFunc->func;
        parameters = funcDecl->parameters;
        semanticFunc->returnType = resolveType(semantic, funcDecl->type, 0);
    }

    int success = semanticFunc->returnType != NULL;

    ParamNode** orderedParams = NULL;
    size_t positionalCount = 0;

    for (ParamNode* paramNode = parameters; paramNode != NULL; paramNode = paramNode->next) {
        arrput(orderedParams, paramNode);

        if (paramNode->paramType == RequiredPositionalType || paramNode->paramType == OptionalPositionType) {
            positionalCount++;
        }
    }

    size_t count = arrlenu(orderedParams);

    if (count > positionalCount + 1) {
        qsort(orderedParams + positionalCount, count - positionalCount, sizeof(*orderedParams), compareNamedParams);
    }

    for (size_t i = 0; i < count; i++) {
        ParamNode* paramNode = orderedParams[i];

        SemanticType* paramType = resolveType(semantic, paramNode->type, 0);

        if (paramType == NULL) {
            success = 0;
        }

        if (mapGet(&semanticFunc->parameters, paramNode->id) != NULL) {
            duplicateDefinition(paramNode->id);
            success = 0;
            continue;
        }

        SemanticParam* semanticParam = calloc(1, sizeof(SemanticParam));

        semanticParam->paramNode = paramNode;
        semanticParam->type = paramType;

        if (!mapInsert(&semanticFunc->parameters, paramNode->id, semanticParam)) {
            free(semanticParam);
            success = 0;
        }
    }

    arrfree(orderedParams);

    semanticFunc->signatureValid = success;
    return success;
}


int resolveFuncSignaturesInMap(SemanticProgram* semantic, const Map* functions) {
    int success = 1;

    for (size_t i = 0; i < mapSize(functions); i++) {
        SemanticFunc* semanticFunc = mapValueAt(functions, i);

        if (!resolveFunctionSignature(semantic, semanticFunc)) {
            success = 0;
        }
    }

    return success;
}


int resolveClassMemberTypes(SemanticProgram* semantic) {
    int success = 1;

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);

        for (size_t j = 0; j < mapSize(&semanticClass->fields); j++) {
            SemanticVar* field = mapValueAt(&semanticClass->fields, j);

            if (field->declType == NULL) {
                // НЕ ЗАБЫТЬ ДОДЕЛТАЬ
                continue;
            }

            field->type = resolveType(semantic, field->declType, 0);
            if (field->type != NULL) {
                field->typeState = VarTypeResolved;
            } 
            else {
                field->typeState = VarTypeFailed;
                success = 0;
            }
        }

        success = resolveFuncSignaturesInMap(semantic, &semanticClass->methods) && success;
        success = resolveFuncSignaturesInMap(semantic, &semanticClass->getters) && success;
        success = resolveFuncSignaturesInMap(semantic, &semanticClass->setters) && success;
        success = resolveFuncSignaturesInMap(semantic, &semanticClass->namedConstructors) && success;

        if (semanticClass->unnamedConstructor != NULL && !resolveFunctionSignature(semantic, semanticClass->unnamedConstructor)) {
            success = 0;
        }
    }

    return success;   
}


int resolveGlobalVarTypes(SemanticProgram* semantic) {
    int success = 1;

    for (TopLevelDeclNode* node = semantic->program->topLevelDeclNode; node != NULL; node = node->next) {
        if (node->type == TopLevelVarDeclType) {
            VarDeclNode* varDecl = node->varDeclNode;

            if (varDecl->type != NULL) {
                SemanticType* varType = resolveType(semantic, varDecl->type, 0);
                
                if (varType == NULL) {
                    success = 0;
                }

                for (VarDeclaratorNode* varDeclarator = varDecl->declarators; varDeclarator != NULL; varDeclarator = varDeclarator->next) {
                    SemanticVar* semanticVar = mapGet(&semantic->globalVars, varDeclarator->id);

                    semanticVar->type = varType;
                    semanticVar->typeState = varType != NULL ? VarTypeResolved : VarTypeFailed;
                }
            }
            
        }
    }

    return success;
}


const char* getPrimitiveTypeName(SemanticTypeEnum type) {
    switch (type) {
        case SemanticTypeInt:
            return "int";
        case SemanticTypeDouble:
            return "double";
        case SemanticTypeBool:
            return "bool";
        case SemanticTypeString:
            return "String";
        case SemanticTypeNull:
            return "Null";
        default:
            return NULL;
    }
}


const char* getArithmeticOperator(ExprNodeType type) {
    switch (type) {
        case AddType:
            return "+";
        case MinusType:
            return "-";
        case MulType:
            return "*";
        case DivType:
            return "/";
        case ModType:
            return "%";
        case IntDivType:
            return "~/";
        default:
            return NULL;
    }
}


int isNumericType(const SemanticType* semanticType, const SemanticClass* numClass) {
    return semanticType->type == SemanticTypeInt || semanticType->type == SemanticTypeDouble || semanticType->semanticClass == numClass;
}


SemanticType* getPrimitiveType(SemanticProgram* semantic, SemanticTypeEnum type) {
    SemanticClass* semanticClass = mapGet(&semantic->baseClasses, getPrimitiveTypeName(type));

    return getSemanticType(semantic, type, semanticClass, NULL);
}

SemanticType* getInferredVariableType(SemanticProgram* semantic, SemanticType* type, VarDeclModifier modifier) {
    if (type->type == SemanticTypeNull && modifier == NoModifier) {
        SemanticClass* class = mapGet(&semantic->baseClasses, "Object");

        return getSemanticType(semantic, SemanticTypeClass, class, NULL);
    }

    return type;
}


void printVariableTypeCycle(TypeStep* step, SemanticVar* startVar) {
    if (step->var != startVar) {
        printVariableTypeCycle(step->prev, startVar);
        fputs(", ", stderr); 
    }

    fputs(step->var->varDecl->id, stderr);
}


void printSemanticType(const SemanticType* semanticType) {
    if (semanticType->type == SemanticTypeArray) {
        fputs("List<", stderr);
        printSemanticType(semanticType->arrayElementType);
        fputs(">", stderr);
        return;
    }

    if (semanticType->semanticClass != NULL) {
        fputs(semanticType->semanticClass->className, stderr);
        return;
    }

    fputs("void", stderr);
}


ExprResult analyzeValueExpr(SemanticContext* context, ExprNode* expr, SemanticType* expectedType) {
    ExprResult result = analyzeExpr(context, expr, expectedType);

    if (result.state == ExprTyped && result.type->type == SemanticTypeVoid) {
        fputs("This expression has a type of 'void' so its value can't be used.\n", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    return result;
}


ExprResult getArithmeticResult(SemanticContext* context, ExprNodeType operation, ExprResult leftResult, ExprResult rightResult, char* operator) {
    SemanticProgram* semantic = context->semantic;
    SemanticClass* numClass = mapGet(&semantic->baseClasses, "num");

   if (leftResult.state == ExprFailed || rightResult.state == ExprFailed) {
        return (ExprResult){ExprFailed, NULL};
    }

    if (leftResult.state == ExprDeferred || rightResult.state == ExprDeferred) {
        return (ExprResult){ExprDeferred, NULL};
    }

    if (leftResult.type->type == SemanticTypeArray && operation == AddType) {
        if (checkAssignable(context, rightResult.type, leftResult.type) == ExprTyped)
            return leftResult;

        fputs("The argument type '", stderr);
        printSemanticType(rightResult.type);
        fputs("' can't be assigned to the parameter type '", stderr);
        printSemanticType(leftResult.type);
        fputs("'.\n", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    const char* requiredType = NULL;
    if (leftResult.type->type == SemanticTypeString && (operation == AddType || operation == MulType)) {
        SemanticTypeEnum expectedOperandType = operation == AddType ? SemanticTypeString : SemanticTypeInt;

        if (rightResult.type->type == expectedOperandType) {
            return leftResult;
        }

        requiredType = getPrimitiveTypeName(expectedOperandType);
    }
    else if(isNumericType(leftResult.type, numClass)) {
        if (isNumericType(rightResult.type, numClass)) {
            if (operation == IntDivType) {
                return (ExprResult){ExprTyped, getPrimitiveType(semantic, SemanticTypeInt)};
            }

            if (operation == DivType || leftResult.type->type == SemanticTypeDouble || rightResult.type->type == SemanticTypeDouble) {
                return (ExprResult){ExprTyped, getPrimitiveType(semantic, SemanticTypeDouble)};
            }

            if (leftResult.type->type == SemanticTypeInt && rightResult.type->type == SemanticTypeInt) {
                return leftResult;
            }

            return (ExprResult){ExprTyped, getSemanticType(semantic, SemanticTypeClass, numClass, NULL)};
        }

        requiredType = "num";
    }

    if (requiredType != NULL) {
        fputs("The argument type '", stderr);
        printSemanticType(rightResult.type);
        fprintf(stderr, "' can't be assigned to the parameter type '%s'.\n", requiredType);
    }
    else {
        fprintf(stderr, "The operator '%s' isn't defined for the type '", operator);
        printSemanticType(leftResult.type);
        fprintf(stderr, "'. Try defining the operator '%s'.\n", operator);
    }

    return (ExprResult){ExprFailed, NULL};
}


ExprResult analyzeArithmetic(SemanticContext* context, ExprNode* expr, SemanticType* expectedType, const char* operator) {
    SemanticProgram* semantic = context->semantic;
    SemanticClass* numClass = mapGet(&semantic->baseClasses, "num");

    SemanticType* leftExpextedType = expr->type == AddType && getListElementType(expectedType) != NULL ? expectedType : NULL;
    ExprResult leftResult = analyzeValueExpr(context, expr->left, leftExpextedType);

    SemanticType* rightExpectedType = NULL;

    if (leftResult.state == ExprTyped && expr->type == AddType && leftResult.type->type == SemanticTypeArray) {
        rightExpectedType = leftResult.type;
    }
    else if (leftResult.state == ExprTyped && expectedType != NULL && expectedType->type == SemanticTypeDouble && isNumericType(leftResult.type, numClass) && leftResult.type->type != SemanticTypeDouble && expr->type != DivType && expr->type != IntDivType) {
        rightExpectedType = expectedType;
    } 

    ExprResult rightResult = analyzeValueExpr(context, expr->right, rightExpectedType);

    return getArithmeticResult(context, expr->type, leftResult, rightResult, operator);
}

// ----доп анализ expr----
//----(логические)----
ExprResult boolResulFromOperands(SemanticContext* context, ExprState left, ExprState right) {
    if (left == ExprFailed || right == ExprFailed)
        return (ExprResult){ExprFailed, NULL};

    if (left == ExprDeferred || right == ExprDeferred)
        return (ExprResult){ExprDeferred, NULL};

    return (ExprResult){ExprTyped, getPrimitiveType(context->semantic, SemanticTypeBool)};
}

ExprState analyzeEqualityOperand(SemanticContext* context, ExprNode* operand) {
    if (operand->type == NullType) {
        operand->semanticType = getPrimitiveType(context->semantic, SemanticTypeNull);

        return ExprTyped;
    }

    return analyzeValueExpr(context, operand, NULL).state;
}

ExprResult analyzeComparisonOperands(SemanticContext* context, ExprNode* expr, char* op) {
    ExprResult left = analyzeValueExpr(context, expr->left, NULL);
    ExprResult right = analyzeValueExpr(context, expr->right, NULL);

    if (left.state != ExprTyped || right.state != ExprTyped)
        return boolResulFromOperands(context, left.state, right.state);

    SemanticClass* numClass = mapGet(&context->semantic->baseClasses, "num");

    if (!isNumericType(left.type, numClass)) {
        fprintf(stderr, "The operator '%s' isn't defined for the type '", op);
        printSemanticType(left.type);
        fprintf(stderr, "'.\nTry defining the operator '%s'.\n", op);

        return (ExprResult){ExprFailed, NULL};
    }

    if (!isNumericType(right.type, numClass)) {
        fputs("The argument type '", stderr);
        printSemanticType(right.type);
        fputs("' can't be assigned to the parameter type 'num'.\n", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    return boolResulFromOperands(context, left.state, right.state);
}

ExprResult analyzeLogicalOperands(SemanticContext* context, ExprNode* expr, char* op) {
    SemanticType* boolType = getPrimitiveType(context->semantic, SemanticTypeBool);
    ExprResult left = analyzeValueExpr(context, expr->left, boolType);
    ExprResult right = analyzeValueExpr(context, expr->right, boolType);

    if ((left.state == ExprTyped && left.type->type != SemanticTypeBool) || (right.state == ExprTyped && right.type->type != SemanticTypeBool)) {
        fprintf(stderr, "The operands of the operator '%s' must be assignable to 'bool'.\n", op);

        return (ExprResult){ExprFailed, NULL};
    }

    return boolResulFromOperands(context, left.state, right.state);
}
//----(логические)----


//----(присваивание)----
ExprResult analyzeAssignableTargetInternal(SemanticContext* context, ExprNode* target, ClassMemberAccess access) {
    target->local = NULL;

    if (target->insideParens && (access == MemberUpdate || target->type != IdType)) {
        fputs("Can't assign to a parenthesized expression.\n", stderr);
        return (ExprResult){ExprFailed, NULL};
    }

    if (target->type == AccessFieldType) {
        return analyzeMemberAccess(context, target, access);
    }

    if (target->type == AccessArrElementType)
        return analyzeListIndex(context, target, access);

    if (target->type != IdType) {
        if (isAssignable(target))
            return (ExprResult){ExprDeferred, NULL};
        
        fputs("Missing selector such as '.identifier' or '[0]'.\n", stderr);
        return (ExprResult){ExprFailed, NULL};
    }

    char* name = target->id;
    LocalDeclaration* local = findLocal(context, name);

    if (!checkLocalDeclared(local,name))
        return (ExprResult){ExprFailed, NULL};

    ExprResult member;
    if (local == NULL && tryAnalyzeLocalMember(context, target, access, &member)) {
        return member;
    }

    SemanticVar* global = local == NULL ? mapGet(&context->semantic->globalVars, name) : NULL;

    if (local == NULL && global == NULL) {
        fprintf(stderr, "Undefined name '%s'.\n", name);
        return (ExprResult){ExprFailed, NULL};
    }

    VarDeclModifier modifier = local != NULL ? local->modifer : global->modifier;
    
    if (modifier != NoModifier) {
        if (modifier == ConstModifier)
            fprintf(stderr, "%s variables can't be assigned a value after initialization.\n",name);
        else 
            fprintf(stderr, "The final variable '%s' can only be set once.\n", name);
        return (ExprResult){ExprFailed, NULL};
    }

    if (local != NULL) {
        if (local->type == NULL)
            return (ExprResult){ExprFailed, NULL};

        target->local = local;
        return (ExprResult){ExprTyped, local->type};
    }

    target->semanticVar = global;

    return resolveVariableType(context, global);
}


ExprResult analyzeAssignableTarget(SemanticContext* context, ExprNode* target, ClassMemberAccess access) {
    if (target != NULL) {
        target->semanticVar = NULL;
        target->semanticAccessor = NULL;
    }

    ExprResult result = analyzeAssignableTargetInternal(context, target, access);

    if (target != NULL) {
        target->semanticType = result.state == ExprTyped ? result.type : NULL;
    }

    return result;
}


ExprResult checkAssignmentValue(SemanticContext* context, SemanticType* targetType, ExprResult value) {
    if (value.state != ExprTyped || checkAssignable(context, value.type, targetType) == ExprTyped)
        return value;

    fputs("A value of type '", stderr);
    printSemanticType(value.type);
    fputs("' can't be assigned to a variable of type '", stderr);
    printSemanticType(targetType);
    fputs("'.\n", stderr);

    return (ExprResult){ExprFailed, NULL};
}


SemanticType* getCommonType(SemanticContext* context, SemanticType* left, SemanticType* right) {
    SemanticProgram* semantic = context->semantic;

    if (left->type == SemanticTypeVoid || right->type == SemanticTypeVoid)
        return getSemanticType(semantic, SemanticTypeVoid, NULL, NULL);

    if (checkAssignable(context, left, right) == ExprTyped)
        return right;

    if (checkAssignable(context, right, left) == ExprTyped)
        return left;

    if (left->type == SemanticTypeArray && right->type == SemanticTypeArray) {
        SemanticType* elementType = getCommonType(context, left->arrayElementType, right->arrayElementType);

        return getListType(context, elementType);
    }

    for (SemanticClass* leftClass = left->semanticClass; leftClass != NULL; leftClass = leftClass->parent) {
        for (SemanticClass* rightClass = right->semanticClass; rightClass != NULL; rightClass = rightClass->parent) {
            if (leftClass == rightClass)
                return getSemanticType(semantic, leftClass->instanceType, leftClass, NULL);
        }
    }
}


ExprResult analyzeAssignable(SemanticContext* context, ExprNode* expr) {
    ExprResult target = analyzeAssignableTarget(context, expr->left, MemberWrite);

    if (target.state != ExprTyped)
        return target;

    ExprResult value = analyzeValueExpr(context, expr->right, target.type);

    return checkAssignmentValue(context, target.type, value);
}


ExprResult analyzeCompoundAssignment(SemanticContext* context, ExprNode* expr, ExprNodeType operation) {
    ExprResult target = analyzeUpdateTarget(context, expr->left);

    if (target.state != ExprTyped)
        return target;

    SemanticType* rightExpextedType = operation == AddType && target.type->type == SemanticTypeArray ? target.type : NULL;

    ExprResult right = analyzeValueExpr(context, expr->right, rightExpextedType);
    ExprResult value = getArithmeticResult(context, operation, target, right, getArithmeticOperator(operation));

    return checkAssignmentValue(context, target.type, value);
}


ExprResult analyzeIncDec(SemanticContext* context, ExprNode* operand, ExprNodeType operation) {
    ExprResult target = analyzeUpdateTarget(context, operand);

    if (target.state != ExprTyped)
        return target;

    ExprResult one = {ExprTyped, getPrimitiveType(context->semantic, SemanticTypeInt)};
    ExprResult value = getArithmeticResult(context, operation, target, one, getArithmeticOperator(operation));

    return checkAssignmentValue(context, target.type, value);
}


ExprResult analyzeTernaryOperator(SemanticContext* context, ExprNode* expr, SemanticType* expectedType) {
    SemanticType* boolType = getPrimitiveType(context->semantic, SemanticTypeBool);

    ExprResult condition = analyzeValueExpr(context, expr->left, boolType);
    ExprResult trueResult = analyzeExpr(context, expr->center, expectedType);
    ExprResult falseResult = analyzeExpr(context, expr->right, expectedType);

    if (condition.state == ExprTyped && condition.type->type != SemanticTypeBool) {
        fputs("Conditions must have a static type of 'bool'.", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    if (condition.state == ExprFailed || trueResult.state == ExprFailed || falseResult.state == ExprFailed)
        return (ExprResult){ExprFailed, NULL};

    if (condition.state == ExprDeferred || trueResult.state == ExprDeferred || falseResult.state == ExprDeferred)
        return (ExprResult){ExprDeferred, NULL};
    
    SemanticType* type = getCommonType(context, trueResult.type, falseResult.type);

    return (ExprResult){ExprTyped, type};
}

//----(присваивание)----


//----(списки)----
SemanticType* getListType(SemanticContext* context, SemanticType* elementType) {
    SemanticClass* listClass = mapGet(&context->semantic->baseClasses, "List");

    return getSemanticType(context->semantic, SemanticTypeArray, listClass, elementType);
}

SemanticType* getListElementType(SemanticType* type) {
    if (type != NULL && type->type == SemanticTypeArray)
        return type->arrayElementType;
    return NULL;
}


ExprResult analyzeListLiteral(SemanticContext* context, ExprNode* expr, SemanticType* expectedType) {
    SemanticType* elementType = getListElementType(expectedType);

    if (expr->typeNode != NULL) {
        elementType = resolveScopedType(context, expr->typeNode, 1);

        if (elementType == NULL)
            return (ExprResult){ExprFailed, NULL};
    }

    if (elementType == NULL) {
        fputs("Expected a type name.", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    for (ExprNode* item = expr->left; item != NULL; item = item->next) {
        ExprResult value = analyzeValueExpr(context, item, elementType);

        if (value.state != ExprTyped)
            return value;

        if (checkAssignable(context, value.type, elementType) != ExprTyped) {
            fputs("The element type '", stderr);
            printSemanticType(value.type);
            fputs("' can't be assigned to the list type '", stderr);
            printSemanticType(elementType);
            fputs("'.\n", stderr);

            return (ExprResult){ExprFailed, NULL};
        }
    }

    return (ExprResult){ExprTyped, getListType(context, elementType)};
}

ExprResult analyzeListIndex(SemanticContext* context, ExprNode* expr, ClassMemberAccess access) {
    ExprResult list = analyzeValueExpr(context, expr->left, NULL);

    if (list.state != ExprTyped)
        return list;

    SemanticType* elementType = getListElementType(list.type);

    if (list.type->type == SemanticTypeString) {
        if (access != MemberRead) {
            fputs("The operator '[]=' isn't defined for the type 'String'.\n", stderr);

            return (ExprResult){ExprFailed, NULL};
        }

        elementType = getPrimitiveType(context->semantic, SemanticTypeString);
    }

    if (elementType == NULL) {
        fputs("The operator '[]' isn't defined for the type '", stderr);
        printSemanticType(list.type);
        fputs("'.", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    SemanticType* intType = getPrimitiveType(context->semantic, SemanticTypeInt);
    ExprResult index = analyzeValueExpr(context, expr->right, intType);

    if (index.state != ExprTyped)
        return index;

    if (index.type->type != SemanticTypeInt) {
        fputs("The argument type '", stderr);
        printSemanticType(index.type);
        fputs("' can't be assigned to the parameter type 'int'.\n", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    return (ExprResult){ExprTyped, elementType};
}
//----(списки)----


ExprResult analyzeTypeOperator(SemanticContext* context, ExprNode* expr) {
    SemanticProgram* semantic = context->semantic;
    SemanticType* targetType = resolveScopedType(context, expr->typeNode, 0);

    ExprResult operand = expr->type == AsType ? analyzeExpr(context, expr->left, NULL) : analyzeValueExpr(context, expr->left, NULL);

    if (targetType == NULL || operand.state == ExprFailed)
        return (ExprResult){ExprFailed, NULL};

    if (targetType->type == SemanticTypeVoid) {
        fputs("Expected a type name.", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    if (operand.state != ExprTyped)
        return operand;

    if (expr->type == AsType)
        return (ExprResult){ExprTyped, targetType};

    return (ExprResult){ExprTyped, getPrimitiveType(semantic, SemanticTypeBool)};
}

// ----доп анализ expr----


ExprResult analyzeExprInternal(SemanticContext* context, ExprNode* expr, SemanticType* expectedType) {
    if (expr == NULL) {
        return (ExprResult){ExprDeferred, NULL};
    }

    SemanticProgram* semantic = context->semantic;
    SemanticTypeEnum type;

    switch (expr->type) {
        case IntType:
            type = expectedType != NULL && expectedType->type == SemanticTypeDouble ? SemanticTypeDouble : SemanticTypeInt;
            break;
        case DoubleType:
            type = SemanticTypeDouble;
            break;
        case BoolType:
            type = SemanticTypeBool;
            break;
        case StringType:
            type = SemanticTypeString;
            break;
        case NullType:
            type = SemanticTypeNull;
            break;
        case ListLiteralType:
            return analyzeListLiteral(context, expr, expectedType);
        case AccessArrElementType:
            return analyzeListIndex(context, expr, MemberRead);
        case EqType:
            return analyzeAssignable(context, expr);
        case AddAssignType:
            return analyzeCompoundAssignment(context, expr, AddType);
        case SubAssignType:
            return analyzeCompoundAssignment(context, expr, MinusType);
        case MulAssignType:
            return analyzeCompoundAssignment(context, expr, MulType);   
        case DivAssignType:
            return analyzeCompoundAssignment(context, expr, DivType);     
        case ModAssignType:
            return analyzeCompoundAssignment(context, expr, ModType);     
        case IntDivAssignType:
            return analyzeCompoundAssignment(context, expr, IntDivType);  
        case IncPostfixType:
            return analyzeIncDec(context, expr->left, AddType);
        case DecPostfixType:
            return analyzeIncDec(context, expr->left, MinusType);
        case IncPrefixType:
            return analyzeIncDec(context, expr->right, AddType);
        case DecPrefixType:
            return analyzeIncDec(context, expr->right, MinusType);                    
        case EqEqType:
        case NEqType: {
            ExprState left = analyzeEqualityOperand(context, expr->left);
            ExprState right = analyzeEqualityOperand(context, expr->right);
            
            return boolResulFromOperands(context, left, right);
        }
        case LessType:
            return analyzeComparisonOperands(context, expr, "<");
        case GreaterType:
            return analyzeComparisonOperands(context, expr, ">");
        case LEqType:
            return analyzeComparisonOperands(context, expr, "<=");
        case GEqType: 
            return analyzeComparisonOperands(context, expr, ">=");
        case IsType:
        case AsType:
        case NIsType:
            return analyzeTypeOperator(context, expr);
        case NotType: {
            SemanticType* boolType = getPrimitiveType(context->semantic, SemanticTypeBool);
            ExprResult operand = analyzeValueExpr(context, expr->right, boolType);

            if (operand.state != ExprTyped)
                return operand;

            if (operand.type->type != SemanticTypeBool) {
                fputs("A negation operand must have a static type of 'bool'.\nTry changing the operand to the '!' operator.\n", stderr);

                return (ExprResult){ExprFailed, NULL};
            }

            return (ExprResult){ExprTyped, boolType};

        }
        case LogAndType:
            return analyzeLogicalOperands(context, expr, "&&");
        case LogOrType: 
            return analyzeLogicalOperands(context, expr, "||");
        case TernaryOperatorType:
            return analyzeTernaryOperator(context, expr, expectedType);
        case IdType:
            return analyzeIdentifier(context, expr);
        case FuncType:
            return analyzeFuncCall(context, expr);
        case NewClassType:
            return analyzeNewExpr(context, expr);
        case MethodType:
            return analyzeMemberAccess(context, expr, MemberCall);
        case AccessFieldType:
            return analyzeMemberAccess(context, expr, MemberRead);
        case ThisType: {
            if (!canUseThis(context)) {
                fputs("Invalid reference to 'this' expression.\n", stderr);

                return (ExprResult){ExprFailed, NULL};
            }

            SemanticClass* owner = context->currentClass;
            SemanticType* type = getSemanticType(semantic, owner->instanceType, owner, NULL);

            return (ExprResult){ExprTyped, type};
        }
        case SuperType: {
            fputs("Can't use 'super' as an expression.\n", stderr);

            return (ExprResult){ExprFailed, NULL};
        }
        case UminusType: {
            ExprNode* right = expr->right;
            SemanticType* rightExpectedType = right->type == IntType && !right->insideParens ? expectedType : NULL;

            ExprResult rightResult = analyzeValueExpr(context, right, rightExpectedType);

            if (rightResult.state != ExprTyped || isNumericType(rightResult.type, mapGet(&semantic->baseClasses, "num"))) {
                return rightResult;
            }

            fputs("The operator 'unary-' isn't defined for the type '", stderr);
            printSemanticType(rightResult.type);
            fputs("'. Try defining the operator 'unary-'.\n", stderr);
            return (ExprResult){ExprFailed, NULL};
        }
        default: {
            const char* operator = getArithmeticOperator(expr->type);

            if (operator != NULL) {
                return analyzeArithmetic(context, expr, expectedType, operator);
            }

            return (ExprResult){ExprDeferred, NULL};
        }
    }

    return (ExprResult){ExprTyped, getPrimitiveType(semantic, type)};
}


ExprResult analyzeExpr(SemanticContext* context, ExprNode* expr, SemanticType* expectedType) {
    if (expr != NULL) {
        expr->semanticVar = NULL;
        expr->semanticAccessor = NULL;
    }

    ExprResult result = analyzeExprInternal(context, expr, expectedType);

    if (expr != NULL) {
        expr->semanticType = result.state == ExprTyped ? result.type : NULL;
    }

    return result;
}


ExprResult analyzeVariableInitializer(SemanticProgram* semantic, SemanticVar* var, SemanticType* expectedType, TypeStep* steps) {
    SemanticContext* init = calloc(1, sizeof(SemanticContext));
    init->semantic = semantic;
    init->currentClass = var->owner;
    init->typeStep = steps;

    ExprResult result = analyzeValueExpr(init, var->varDecl->init, expectedType);

    free(init);
    return result;
}


ExprResult resolveVariableType(SemanticContext* context, SemanticVar* semanticVar) {
    if (semanticVar->declType != NULL) {
        if (semanticVar->type == NULL) {
            return (ExprResult){ExprFailed, NULL};
        }

        return (ExprResult){ExprTyped, semanticVar->type};
    }

    switch (semanticVar->typeState) {
        case VarTypeResolved:
            return (ExprResult){ExprTyped, semanticVar->type};
        case VarTypeFailed:
            return (ExprResult){ExprFailed, NULL};
        case VarTypeDeferred:
            return (ExprResult){ExprDeferred, NULL};
        case VarTypeResolving: {
            const char* varName = semanticVar->varDecl->id;

            fprintf(stderr, "The type of '%s' can't be inferred because it depends on itself through the cycle: ", varName);
            printVariableTypeCycle(context->typeStep, semanticVar);
            fputs(". Try adding an explicit type to one or more of the variables in the cycle in order to break the cycle.\n", stderr);

            semanticVar->typeState = VarTypeFailed;
            return (ExprResult){ExprFailed, NULL};
        }
        case VarTypeUnknown:
            break;
    }

    if (semanticVar->varDecl->init == NULL) {
        semanticVar->typeState = VarTypeFailed;

        return (ExprResult){ExprFailed, NULL};
    }

    semanticVar->typeState = VarTypeResolving;

    TypeStep* newStep = calloc(1, sizeof(TypeStep));
    newStep->var = semanticVar;
    newStep->prev = context->typeStep;

    ExprResult result = analyzeVariableInitializer(context->semantic, semanticVar, NULL, newStep);
    
    free(newStep);

    switch (result.state) {
        case ExprTyped:
            result.type = getInferredVariableType(context->semantic, result.type, semanticVar->modifier);

            semanticVar->type = result.type;
            semanticVar->typeState = VarTypeResolved;
            break;
        case ExprFailed:
            semanticVar->typeState = VarTypeFailed;
            break;
        case ExprDeferred:
            semanticVar->typeState = VarTypeDeferred;
            break;
    }

    return result;
}


SemanticVar* findExtendsStaticField(SemanticClass* owner, const char* name) {
    if (owner == NULL || isPrivateMemberName(name)) {
        return NULL;
    }

    for (SemanticClass* parent = owner->parent; parent != NULL; parent = parent->parent) {
        SemanticVar* field = mapGet(&parent->fields, name);
        
        if (field != NULL && field->isStatic) {
            return field;
        }
    }

    return NULL;
}


ExprResult analyzeIdentifier(SemanticContext* context, ExprNode* expr) {
    char* id = expr->id;
    expr->local = NULL;

    LocalDeclaration* local = findLocal(context, id);

    if (!checkLocalDeclared(local, id))
        return (ExprResult){ExprFailed, NULL};

    if (local != NULL) {
        if (local->type == NULL)
            return (ExprResult){ExprFailed, NULL};

        expr->local = local;
        return (ExprResult){ExprTyped, local->type};
    }

    ExprResult member;
    if (tryAnalyzeLocalMember(context, expr, MemberRead, &member)) {
        return member;
    }
    
        // SemanticVar* field = findInitializerField(context, id);
    // if (IsInitializerFieldInScope(context, field)) {
    //     if (!field->isStatic) {
    //         fprintf(stderr, "The instance member '%s' can't be accessed in an initializer. Try replacing the reference to the instance member with a different expression.\n", id);

    //         return (ExprResult){ExprFailed, NULL};
    //     }

    //     return resolveVariableType(context, field);
    // }

    SemanticProgram* semantic = context->semantic;
    SemanticVar* semanticVar = mapGet(&semantic->globalVars, id);

    if (semanticVar != NULL) {
        expr->semanticVar = semanticVar;
        return resolveVariableType(context, semanticVar);
    }

    if (mapGet(&semantic->functions, id) != NULL) {
        fputs("Functions can't be used as values.\n", stderr);
        return (ExprResult){ExprFailed, NULL};
    }

    if (mapGet(&semantic->classes, id) != NULL || mapGet(&semantic->baseClasses, id) != NULL) {
        fputs("Classes can't be used as values.\n", stderr);
        return (ExprResult){ExprFailed, NULL};
    }

    if (mapGet(&semantic->baseFunctions, id) != NULL) {
        fputs("Functions can't be used as values.\n", stderr);
        return (ExprResult){ExprFailed, NULL};
    }

    SemanticVar* field = findExtendsStaticField(context->currentClass, id);

    if (field != NULL) {
        fprintf(stderr, "Static members from supertypes must be qualified by the name of the defining type. Try adding '%s.' before the name.\n", field->owner->className);

        return (ExprResult){ExprFailed, NULL};
    }

    fprintf(stderr, "Undefined name '%s'. Try correcting the name to one that is defined, or defining the name.\n", id);

    return (ExprResult){ExprFailed, NULL};
}


ExprState checkAssignable(SemanticContext* context, SemanticType* value, SemanticType* target) {
    if (value == target) {
        return ExprTyped;
    }

    if (value->type == SemanticTypeVoid || target->type == SemanticTypeVoid)
        return ExprFailed;

    if (value->type == SemanticTypeNull)
        return ExprTyped;

    if (target->type == SemanticTypeNull)
        return ExprFailed;

    if (value->type == SemanticTypeArray && target->type == SemanticTypeArray) {
        return checkAssignable(context, value->arrayElementType, target->arrayElementType);
    }

    if (value->type != SemanticTypeVoid && target->semanticClass == mapGet(&context->semantic->baseClasses, "Object")) {
        return ExprTyped;
    }

    for (SemanticClass* semanticClass = value->semanticClass; semanticClass != NULL; semanticClass = semanticClass->parent) {
        if (semanticClass == target->semanticClass) {
            return ExprTyped;
        }
    }

    return ExprFailed;
}


SemanticFunc* findExtendsMethod(SemanticClass* parent, const char* name) {
    if (isPrivateMemberName(name)) {
        return NULL;
    }

    while (parent != NULL) {
        SemanticFunc* method = mapGet(&parent->methods, name);

        if (method != NULL && !method->isStatic) {
            return method;
        }

        parent = parent->parent;
    }

    return NULL;
}


int hasSameMethodSignature(SemanticFunc* method, SemanticFunc* extendsMethod) {
    if (method->returnType != extendsMethod->returnType || mapSize(&method->parameters) != mapSize(&extendsMethod->parameters)) {
        return 0;
    }

    for (size_t i = 0; i < mapSize(&extendsMethod->parameters); i++) {
        SemanticParam* baseParam = mapValueAt(&extendsMethod->parameters, i);
        ParamNode* baseNode = baseParam->paramNode;
        SemanticParam* param;

        if (baseNode->paramType == RequiredPositionalType || baseNode->paramType == OptionalPositionType) {
            param = mapValueAt(&method->parameters, i);
        }
        else {
            param = mapGet(&method->parameters, baseNode->id);
        }

        if (param == NULL || param->paramNode->paramType != baseNode->paramType || param->type != baseParam->type) {
            return 0;
        }
    }

    return 1;
}


void printMethodSignature(const SemanticFunc* method) {
    printSemanticType(method->returnType);
    fputs(" Function(", stderr);

    char groupEnd = '\0';

    for (size_t i = 0; i < mapSize(&method->parameters); i++) {
        SemanticParam* param = mapValueAt(&method->parameters, i);
        ParamNode* node = param->paramNode;

        int isNamed = node->paramType == RequiredNamedType || node->paramType == OptionalNamedType;

        if (i > 0) {
            fputs(", ", stderr);
        }

        if (groupEnd == '\0') {
            if (node->paramType == OptionalPositionType) {
                fputs("[", stderr);
                groupEnd = ']';
            }
            else if (isNamed) {
                fputs("{", stderr);
                groupEnd = '}';
            }
        }

        if (node->paramType == RequiredNamedType) {
            fputs("required ", stderr);
        }

        printSemanticType(param->type);
        if (isNamed) {
            fprintf(stderr, " %s", node->id);
        }
    }

    if (groupEnd != '\0') {
        fputc(groupEnd, stderr);
    }

    fputs(")", stderr);
}


int checkMethodOverrides(SemanticProgram* semantic) {
    Map* classes = &semantic->classes;
    int success = 1;

    for (size_t i = 0; i < mapSize(classes); i++) {
        SemanticClass* semanticClass = mapValueAt(classes, i);

        for (size_t j = 0; j < mapSize(&semanticClass->methods); j++) {
            SemanticFunc* method = mapValueAt(&semanticClass->methods, j);

            if (method->isStatic || !method->signatureValid) {
                continue;
            }

            SemanticFunc* extendsMethod = findExtendsMethod(semanticClass->parent, method->name);

            if (extendsMethod == NULL || !extendsMethod->signatureValid || hasSameMethodSignature(method, extendsMethod)) {
                continue;
            }
            else {
                fprintf(stderr, "'%s.%s' ('", method->owner->className, method->name);
                printMethodSignature(method);

                fprintf(stderr, "') isn't a valid override of '%s.%s' ('", extendsMethod->owner->className, extendsMethod->name);
                printMethodSignature(extendsMethod);

                fputs("').\n", stderr);

                success = 0;
            }
        }
    }

    return success;
}


SemanticType* getMemberValueType(SemanticType* declType, int inListElement, SemanticType* receiverType) {
    if (!inListElement) {
        return declType;
    }

    SemanticType* elementType = getListElementType(receiverType);

    if (elementType == NULL) {
        fputs("Error, function: getMemberValueType", stderr);
    }

    return elementType;
}


ExprState bindCallArguments(SemanticContext* context, SemanticFunc* target, ArgNode* arguments, SemanticType* receiverType, SemanticCall** binding) {
    if (*binding != NULL) {
        free((*binding)->argsByParam);

        (*binding)->argsByParam = NULL;
        (*binding)->target = NULL;
    }

    Map* parameters = &target->parameters;

    size_t paramsCount = mapSize(parameters);
    size_t requiredPositional = 0;
    size_t maxPositional = 0;

    ParamType paramType = RequiredPositionalType;

    while (maxPositional < paramsCount && paramType != RequiredNamedType && paramType != OptionalNamedType) {
        SemanticParam* param = mapValueAt(parameters, maxPositional);
        paramType = param->paramNode->paramType;

        if (paramType == RequiredPositionalType) {
            requiredPositional++;
        }

        if (paramType != RequiredNamedType && paramType != OptionalNamedType) {
            maxPositional++;
        }
    }

    ArgNode** argsByParam = NULL;
    if (paramsCount != 0) {
        argsByParam = calloc(paramsCount, sizeof(*argsByParam));

        if (argsByParam == NULL) {
            return ExprFailed;
        }
    }

    ExprState state = ExprTyped;
    size_t actualPositional = 0;

    for (ArgNode* arg = arguments; arg != NULL; arg = arg->next) {
        size_t slot = -1;

        if (arg->name == NULL) {
            if (actualPositional < maxPositional) {
                slot = actualPositional;
            }

            actualPositional++;
        }
        else {
            for (size_t i = maxPositional; i < paramsCount; i++) {
                SemanticParam* semanticParam = mapValueAt(parameters, i);

                if (strcmp(semanticParam->paramNode->id, arg->name) == 0) {
                    slot = i;
                    break;
                }
            }

            if (slot == -1) {
                fprintf(stderr, "The named parameter '%s' isn't defined. Try correcting the name to an existing named parameter's name, or defining a named parameter with the name '%s'.\n", arg->name, arg->name);

                state = ExprFailed;
            }
        }

        SemanticType* expectedType = NULL;
        if (slot < paramsCount && slot != -1) {
            SemanticParam* semanticParam = mapValueAt(parameters, slot);
            expectedType = getMemberValueType(semanticParam->type, semanticParam->isListElement, receiverType);

            if (expectedType == NULL && semanticParam->isListElement) {
                state = ExprFailed;
            }

            if (argsByParam[slot] != NULL) {
                fprintf(stderr, "The argument for the named parameter '%s' was already specified. Try removing one of the named arguments, or correcting one of the names to reference a different named parameter.\n", semanticParam->paramNode->id);
                
                state = ExprFailed;
            }
            else {
                argsByParam[slot] = arg;
                arg->paramIndex = slot;
            }
        }

        ExprResult value = analyzeValueExpr(context, arg->value, expectedType);
        ExprState argState = value.state;

        if (value.state == ExprTyped && expectedType != NULL) {
            argState = checkAssignable(context, value.type, expectedType);

            if (argState == ExprFailed) {
                fputs("The argument type '", stderr);
                printSemanticType(value.type);
                fputs("' can't be assigned to the parameter type '", stderr);
                printSemanticType(expectedType);
                fputs("'.\n", stderr);
            }
        }

        if (argState == ExprFailed) {
            state = ExprFailed;
        }
        else if (argState == ExprDeferred && state == ExprTyped) {
            state = ExprDeferred;
        }
    }

    if (actualPositional < requiredPositional) {
        const char* name = target->name != NULL ? target->name : target->owner->className;

        fprintf(stderr, "%zu positional arguments expected by '%s', but %zu found. Try adding the missing arguments.\n", requiredPositional, name, actualPositional);

        state = ExprFailed;
    }
    else if (actualPositional > maxPositional) {
        fprintf(stderr, "Too many positional arguments: %zu expected, but %zu found. Try removing the extra arguments.\n", maxPositional, actualPositional);

        state = ExprFailed;
    }

    for (size_t i = maxPositional; i < paramsCount; i++) {
        SemanticParam* semanticParam = mapValueAt(parameters, i);

        if (semanticParam->paramNode->paramType == RequiredNamedType && argsByParam[i] == NULL) {
            fprintf(stderr, "The named parameter '%s' is required, but there's no corresponding argument. Try adding the required argument.\n", semanticParam->paramNode->id);

            state = ExprFailed;
        }
    }

    if (state != ExprTyped) {
        free(argsByParam);
        return state;
    }

    if (*binding == NULL) {
        SemanticCall* call = calloc(1, sizeof(SemanticCall));

        if (call == NULL) {
            free(argsByParam);
            return ExprFailed;
        }

        call->next = context->semantic->calls;
        context->semantic->calls = call;

        *binding = call;
    }

    (*binding)->target = target;
    (*binding)->argsByParam = argsByParam;

    return ExprTyped;
}


SemanticClass* findConstructorClass(SemanticContext* context, const char* name) {
    SemanticProgram* semantic = context->semantic;

    if (findLocal(context, name) != NULL || localMemberShadowsType(context, name)) {
        return NULL;
    }

    SemanticClass* semanticClass = mapGet(&semantic->classes, name);
    if (semanticClass != NULL || topLevelNameTaken(semantic, name)) {
        return semanticClass;
    }

    return mapGet(&semantic->baseClasses, name);
}


SemanticFunc* findConstructor(SemanticClass* semanticClass, const char* name) {
    if (name == NULL) {
        return semanticClass->unnamedConstructor;
    }

    return mapGet(&semanticClass->namedConstructors, name);
}


void printMissingConstructor(SemanticClass* semanticClass, const char* name) {
    if (name == NULL) {
        fprintf(stderr, "The class '%s' doesn't have an unnamed constructor. Try using one of the named constructors defined in '%s'.\n", semanticClass->className, semanticClass->className);
    }
    else {
        fprintf(stderr, "The class '%s' doesn't have a constructor named '%s'. Try invoking a different constructor, or define a constructor named '%s'.\n", semanticClass->className, name, name);
    }
}


ExprResult analyzeConstructorCall(SemanticContext* context, SemanticClass* semanticClass, const char* name, ExprNode* expr) {
    SemanticFunc* target = findConstructor(semanticClass, name);
    if (target == NULL) {
        printMissingConstructor(semanticClass, name);
        return (ExprResult){ExprFailed, NULL};
    }

    if (!checkMemberAccess(context->currentClass, target->owner, name) || !target->signatureValid) {
        return (ExprResult){ExprFailed, NULL};
    }

    if (semanticClass->classDecl != NULL && semanticClass->classDecl->classModifier == AbstractClassModifier) {
        fputs("Abstract classes can't be instantiated. Try creating an instance of a concrete subtype.\n", stderr);
        return (ExprResult){ExprFailed, NULL};
    }

    ExprState state = bindCallArguments(context, target, expr->args, NULL, &expr->semanticCall);
    if (state != ExprTyped) {
        return (ExprResult){state, NULL};
    }

    SemanticType* instanceType = getSemanticType(context->semantic, semanticClass->instanceType, semanticClass, NULL);

    return (ExprResult){ExprTyped, instanceType};
}


ExprResult analyzeNewExpr(SemanticContext* context, ExprNode* expr) {
    LocalDeclaration* local = findLocal(context, expr->id);

    if (!checkLocalDeclared(local, expr->id))
        return (ExprResult){ExprFailed, NULL};

    SemanticClass* semanticClass = findConstructorClass(context, expr->id);

    if (semanticClass == NULL) {
        fprintf(stderr, "The name '%s' isn't a class. Try correcting the name to match an existing class.\n", expr->id);

        return (ExprResult){ExprFailed, NULL};
    }

    return analyzeConstructorCall(context, semanticClass, expr->constructName, expr);
}


ExprResult analyzeFuncCall(SemanticContext* context, ExprNode* expr) {
    LocalDeclaration* local = findLocal(context, expr->id);

    if (!checkLocalDeclared(local, expr->id))
        return (ExprResult){ExprFailed, NULL};

    if (local != NULL) {
        fputs("The expression doesn't evaluate to a function, so it can't be invoked.\n", stderr);

        return (ExprResult){ExprFailed, NULL};
    }

    ExprResult member;
    if (tryAnalyzeLocalMember(context, expr, MemberCall, &member)) {
        return member;
    }

    // SemanticVar* field = findInitializerField(context, expr->id);
    // if (field != NULL && !field->isStatic) {
    //         fprintf(stderr, "The instance member '%s' can't be accessed in an initializer. Try replacing the reference to the instance member with a different expression.\n", expr->id);

    //         return (ExprResult){ExprFailed, NULL};
    // } 

    // if (findLocal(context, expr->id) != NULL || IsInitializerFieldInScope(context, field)) {
    //     fputs("The expression doesn't evaluate to a function, so it can't be invoked.\n", stderr);
    //     return (ExprResult){ExprFailed, NULL};
    // }

    SemanticProgram* semantic = context->semantic;
    SemanticFunc* target = mapGet(&semantic->functions, expr->id);

    if (target == NULL) {
        if (mapGet(&semantic->globalVars, expr->id) != NULL) {
            fputs("The expression doesn't evaluate to a function, so it can't be invoked.\n", stderr);

            return (ExprResult){ExprFailed, NULL};
        }
        
        SemanticClass* semanticClass = findConstructorClass(context, expr->id);
        if (semanticClass != NULL) {
            return analyzeConstructorCall(context, semanticClass, NULL, expr);
        }

        target = mapGet(&semantic->baseFunctions, expr->id);

        if (target == NULL) {
            fprintf(stderr, "The function '%s' isn't defined. Try importing the library that defines '%s', correcting the name to the name of an existing function, or defining a function named '%s'.\n", expr->id, expr->id, expr->id);
    
            return (ExprResult){ExprFailed, NULL};
        }

    }

    if (!target->signatureValid) {
        return (ExprResult){ExprFailed, NULL};
    }

    ExprState state = bindCallArguments(context, target, expr->args, NULL, &expr->semanticCall);

    return (ExprResult){state, state == ExprTyped ? target->returnType : NULL};
}


int checkVariableInitializer(SemanticContext* context, SemanticVar* semanticVar) {
    if (semanticVar->varDecl->init == NULL) {
        if (semanticVar->modifier == FinalModifier) {
            fprintf(stderr, "The final variable '%s' must be initialized. Try initializing the variable.\n", semanticVar->varDecl->id);

            return 0;
        }

        if (semanticVar->modifier == ConstModifier) {
            return 0;
        }

        return semanticVar->type != NULL;
    }
    
    
    ExprResult value;

    if (semanticVar->declType == NULL) {
        value = resolveVariableType(context, semanticVar);
    }
    else {
        if (semanticVar->type == NULL) {
            return 0;
        }

        value = analyzeVariableInitializer(context->semantic, semanticVar, semanticVar->type, context->typeStep);       
    }

    if (value.state == ExprDeferred) {
        fprintf(stderr, "Error: ExprDeferred; Func: checkVariableInitializer; Var: '%s'.\n", semanticVar->varDecl->id);

        return 0;
    }

    if (value.state == ExprFailed) {
         return 0;
    }

    if (semanticVar->declType == NULL || checkAssignable(context, value.type, semanticVar->type) != ExprFailed) {
        return 1;
    }

    fputs("A value of type '", stderr);
    printSemanticType(value.type);
    fputs("' can't be assigned to a variable of type '", stderr);
    printSemanticType(semanticVar->type);
    fputs("'. Try changing the type of the variable, or casting the right-hand type to '", stderr);
    printSemanticType(semanticVar->type);
    fputs("'.\n", stderr);

    return 0;
}


SemanticClass* resolveSuperclass(SemanticProgram* semantic, ClassDeclNode* classDecl) {
    SemanticClass* objectClass = mapGet(&semantic->baseClasses, "Object");
    const char* parentId = classDecl->parentId;

    if (parentId == NULL) {
        return objectClass;
    }

    SemanticClass* parent = mapGet(&semantic->classes, parentId);

    if (parent != NULL) {
        return parent;
    }

    if (!topLevelNameTaken(semantic, parentId)) {
        parent = mapGet(&semantic->baseClasses, parentId);
    }

    if (parent == NULL) {
        fputs("Classes can only extend other classes. Try specifying a different superclass, or removing the extends clause.\n", stderr);

        return NULL;
    }

    if (parent != objectClass) {
        fprintf(stderr, "Classes can't extend '%s'. Try specifying a different superclass, or removing the extends clause.\n", parentId);

        return NULL;
    }

    return objectClass;
}


void printExtendsCycle(SemanticClass* first) {
    if (first->parent == first) {
        fprintf(stderr, "'%s' can't extend itself.\n", first->className);
        return;
    }

    fprintf(stderr, "'%s' can't be a superinterface of itself: %s", first->className, first->className);

    for (SemanticClass* currentClass = first->parent; currentClass != first; currentClass = currentClass->parent) {
        fprintf(stderr, ", %s", currentClass->className);
    }

    fputs(".\n", stderr);
}


int checkExtendsCycle(SemanticProgram* semantic) {
    Map passed = {0};
    int success = 1;

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* start = mapValueAt(&semantic->classes, i);

        for (SemanticClass* currentClass = start; currentClass != NULL && currentClass->classDecl != NULL; currentClass = currentClass->parent) {
            SemanticClass* prevStart = mapGet(&passed, currentClass->className);

            if (prevStart != NULL) {
                if(prevStart == start) {
                    printExtendsCycle(currentClass);
                    success = 0;
                }

                break; 
            }
            
            mapInsert(&passed, currentClass->className, start);
        }
    }

    mapFree(&passed);
    return success;
}


int resolveClassExtends(SemanticProgram* semantic) {
    int success = 1;

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);
        semanticClass->parent = resolveSuperclass(semantic, semanticClass->classDecl);

        if (semanticClass->parent == NULL) {
            success = 0;
        }
    }

    return checkExtendsCycle(semantic) && success;
}


int checkSelectedClassMethods(SemanticClass* semanticClass) {
    Map requiredMethods = {0};
    Map implementedMethods = {0};
    int collectRequirements = 1;

    for (SemanticClass* current = semanticClass; current != NULL; current = current->parent) {

        if (current != semanticClass && (current->classDecl == NULL || current->classDecl->classModifier != AbstractClassModifier)) {
            collectRequirements = 0;
        }

        for (size_t i = 0; i < mapSize(&current->methods); i++) {
            SemanticFunc* method = mapValueAt(&current->methods, i);

            if (method->isStatic || isPrivateMemberName(method->name)) {
                continue;
            }

            if (method->func == NULL || method->func->body != NULL) {
                mapInsert(&implementedMethods, method->name, method);
            }
            else if (collectRequirements) {
                mapInsert(&requiredMethods, method->name, method);
            }
        }
    }

    int success = 1;

    for (size_t i = 0; i < mapSize(&requiredMethods); i++) {
        SemanticFunc* method = mapValueAt(&requiredMethods, i);

        if (mapGet(&implementedMethods, method->name) == NULL) {
            if (method->owner == semanticClass) {
                fprintf(stderr, "'%s' must have a method body because '%s' isn't abstract. Try making '%s' abstract, or adding a body to '%s'.\n", method->name, semanticClass->className, semanticClass->className, method->name);

                success = 0;
            }
            else {
                fprintf(stderr, "Missing concrete implementation of '%s.%s'. Try implementing the missing method, or make the class '%s' abstract.\n", method->owner->className, method->name, semanticClass->className);
            }

            success = 0;
        }
    }

    mapFree(&requiredMethods);
    mapFree(&implementedMethods);

    return success;
}


int checkAbstractMethods(SemanticProgram* semantic) {
    int success = 1;

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);

        if (semanticClass->classDecl->classModifier != AbstractClassModifier && !checkSelectedClassMethods(semanticClass)) {
            success = 0;
        }
    }

    return success;
}


int registerDefaultConstructorForClass(SemanticProgram* semantic, SemanticClass* semanticClass, const char* classId) {
    if (semanticClass->unnamedConstructor != NULL || mapSize(&semanticClass->namedConstructors) != 0) {
        return 1;
    }

    SemanticFunc* constructor = calloc(1, sizeof(SemanticFunc));
    constructor->constructor = createConstructorDecl(classId, NULL, NULL, NULL, NULL);

    constructor->type = SemanticConstructor;
    constructor->owner = semanticClass;
    constructor->isSemanticCreatedConstructor = 1;

    if (!resolveFunctionSignature(semantic, constructor)) {
        return 0;
    }

    semanticClass->unnamedConstructor = constructor;
    return 1;
}


int registerDefaultConstructors(SemanticProgram* semantic) {
    SemanticClass* objectClass = mapGet(&semantic->baseClasses, "Object");

    if (objectClass == NULL || !registerDefaultConstructorForClass(semantic, objectClass, "Object")) {
        return 0;
    }

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);

        if (!registerDefaultConstructorForClass(semantic, semanticClass, semanticClass->className)) {
            return 0;
        }
    }

    return 1;
}


int checkDefaultSuperConstructor(SemanticFunc* constructor, SemanticFunc* target) {
    SemanticClass* parent = constructor->owner->parent;
    if (parent == NULL) {
        return 1;
    }

    int hasRequiredParams = 0;

    if (target != NULL) {
        if (!target->signatureValid) {
            return 1;
        }

        for (size_t i = 0; i < mapSize(&target->parameters); i++) {
            SemanticParam* param = mapValueAt(&target->parameters, i);
            ParamType type = param->paramNode->paramType;

            if (type == RequiredPositionalType || type == RequiredNamedType) {
                hasRequiredParams = 1;
                break;
            }
        }
    }

    if (target != NULL && !hasRequiredParams) {
        return 1;
    }

    if (constructor->isSemanticCreatedConstructor) {
        fprintf(stderr, "The superclass '%s' doesn't have a zero argument constructor. Try declaring a zero argument constructor in '%s', or declaring a constructor in %s that explicitly invokes a constructor in '%s'.\n", parent->className, parent->className, constructor->owner->className, parent->className);
    }
    else if(target == NULL) {
        printMissingConstructor(parent, NULL);
    }
    else {
        fprintf(stderr, "The implicitly invoked unnamed constructor from '%s' has required parameters. Try adding an explicit super parameter with the required arguments.\n", parent->className);
    }

    return 0;
}


int checkSuperConstructor(SemanticProgram* semantic, SemanticFunc* constructor) {
    SemanticClass* parent = constructor->owner->parent;
    if (parent == NULL) {
        return 1;
    }

    SuperConstructorNode* call = constructor->constructor->superConstructor;
    const char* name = call != NULL ? call->constructorName : NULL;
    SemanticFunc* target = findConstructor(parent, name);

    if (target != NULL && !checkMemberAccess(constructor->owner, target->owner, name)) {
        return 0;
    }

    if (target != NULL && !target->signatureValid) {
        return 1;
    }

    if (call == NULL) {
        if (!checkDefaultSuperConstructor(constructor, target)) {
            return 0;
        }

        SemanticContext context = {0};
        context.semantic = semantic;

        return bindCallArguments(&context, target, NULL, NULL, &constructor->superCall) == ExprTyped;
    }

    if (target == NULL) {
        printMissingConstructor(parent, name);
        return 0;
    }

    if (!constructor->signatureValid) {
        return 1;
    }

    SemanticContext* context = calloc(1, sizeof(SemanticContext));
    context->semantic = semantic;
    context->currentClass = constructor->owner;
    context->currentFunc = constructor;
    context->inSuperInitializer = 1;

    LocalScope scope = {0};
    enterScope(context, &scope);

    int success = addParametersToScope(context, constructor);
    if (success) {
        success = bindCallArguments(context, target, call->arguments, NULL, &constructor->superCall) == ExprTyped;
    }

    leaveScope(context);
    free(context);
    return success;
}


int checkSuperConstructors(SemanticProgram* semantic) {
    int success = 1;

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);

        if (semanticClass->unnamedConstructor != NULL && !checkSuperConstructor(semantic, semanticClass->unnamedConstructor)) {
            success = 0;
        }

        for (size_t j = 0; j < mapSize(&semanticClass->namedConstructors); j++) {
            if (!checkSuperConstructor(semantic, mapValueAt(&semanticClass->namedConstructors, j))) {
                success = 0;
            }
        }
    }

    return success;
}


// int IsInitializerFieldInScope(SemanticContext* context, SemanticVar* field) {
//     return field != NULL && (!field->isStatic || field->owner == context->currentClass);
// }


// SemanticVar* findInitializerField(SemanticContext* context, const char* name) {
//     if (context->currentClass == NULL || context->currentFunc != NULL) {
//         return NULL;
//     }

//     for (SemanticClass* owner = context->currentClass; owner != NULL; owner = owner->parent) {
//         SemanticVar* field = mapGet(&owner->fields, name);

//         if (field != NULL && (owner == context->currentClass || !isPrivateMemberName(name))) {
//             return field;
//         }
//     }

//     return NULL;
// }


int checkFieldInitializers(SemanticContext* context) {
    Map* classes = &context->semantic->classes;
    int success = 1;

    for (size_t i = 0; i < mapSize(classes); i++) {
        SemanticClass* semanticClass = mapValueAt(classes, i);

        for (size_t j = 0; j < mapSize(&semanticClass->fields); j++) {
            SemanticVar* field = mapValueAt(&semanticClass->fields, j);

            if (!checkVariableInitializer(context, field)) {
                success = 0;
            }
        }
    }

    return success;
}


int isPrivateMemberName(const char* name) {
    return name != NULL && name[0] == '_';
}


int checkMemberAccess(SemanticClass* caller, SemanticClass* owner, const char* name) {
    if (!isPrivateMemberName(name) || caller == owner) {
        return 1;
    }

    fprintf(stderr, "The private class member '%s' can only be accessed within the class.\n", name);

    return 0;
}


MemberReceiver resolveMemberReceiver(SemanticContext* context, ExprNode* expr) {
    if (expr != NULL && expr->type == SuperType) {
        if (!canUseThis(context) || expr->insideParens || context->currentClass->parent == NULL) {
            fputs("Invalid context for 'super' invocation.\n", stderr);

            return (MemberReceiver){ExprFailed, NULL, ReceiverSuper};
        }

        return (MemberReceiver){ExprTyped, context->currentClass->parent, ReceiverSuper};
    }

    if (expr != NULL && expr->type == IdType && !expr->insideParens) {
        SemanticClass* owner = findConstructorClass(context, expr->id);
        
        if (owner != NULL) {
            return (MemberReceiver){ExprTyped, owner, ReceiverClass};
        }
    }

    ExprResult value = analyzeValueExpr(context, expr, NULL);

    SemanticClass* owner = value.state == ExprTyped ? value.type->semanticClass : NULL;

    return (MemberReceiver){value.state, owner, ReceiverInstance, value.type};
}


ResolvedMember findDeclMember(SemanticClass* owner, const char* name, ClassMemberAccess access) {
    SemanticVar* field = mapGet(&owner->fields, name);

    if (access == MemberWrite) {
        SemanticFunc* setter = mapGet(&owner->setters, name);

        if (setter != NULL) {
            return (ResolvedMember){owner, NULL, setter};
        }

        if (field != NULL && field->modifier == NoModifier) {
            return (ResolvedMember){owner, field, NULL};
        }

        return (ResolvedMember){0};
    }

    if (field != NULL) {
        return (ResolvedMember){owner, field, NULL};
    }

    SemanticFunc* func = mapGet(&owner->getters, name);
    if (func == NULL) {
        func = mapGet(&owner->methods, name);
    }

    ResolvedMember resolvedMember = {0};
    resolvedMember.owner = func != NULL ? owner : NULL;
    resolvedMember.function = func;

    return resolvedMember;
}


int isStaticMember(ResolvedMember member) {
    return member.field != NULL ? member.field->isStatic : member.function->isStatic;
}


int isAbstractMember(ResolvedMember member) {
    return member.function != NULL && member.function->func != NULL && member.function->func->body == NULL;
}


ResolvedMember findQualifiedMember(MemberReceiver receiver, const char* name, ClassMemberAccess access) {
    ResolvedMember resolvedMember = findDeclMember(receiver.owner, name, access);
    int isSuper = receiver.type == ReceiverSuper;

    if (receiver.type == ReceiverClass || isPrivateMemberName(name) || (receiver.type == ReceiverLocal && resolvedMember.owner != NULL)) {
        return resolvedMember;
    }

    if (resolvedMember.owner != NULL && !isStaticMember(resolvedMember) && (!isSuper || !isAbstractMember(resolvedMember))) {
        return resolvedMember;
    }

    for (SemanticClass* owner = receiver.owner->parent; owner != NULL; owner = owner->parent) {
        ResolvedMember parentMember = findDeclMember(owner, name, access);

        if (parentMember.owner == NULL || isStaticMember(parentMember)) {
            continue;
        }

        if (!isSuper || !isAbstractMember(parentMember)) {
            return parentMember;
        }

        if (resolvedMember.owner == NULL || isStaticMember(resolvedMember)) {
            resolvedMember = parentMember;
        }
    }

    return resolvedMember;
}


ExprResult analyzeMemberAccess(SemanticContext* context, ExprNode* expr, ClassMemberAccess access) {
    MemberReceiver left = resolveMemberReceiver(context, expr->left);

    if (left.state != ExprTyped) {
        return (ExprResult){left.state, NULL};
    }
    if (left.owner == NULL) {
        return (ExprResult){ExprDeferred, NULL};
    }

    if (access == MemberCall && left.type == ReceiverClass && findConstructor(left.owner, expr->id) != NULL) {
        return analyzeConstructorCall(context, left.owner, expr->id, expr);
    }

    MemberSelection selection = selectMember(left, expr->id, access);

    return analyzeSelectedMember(context, left, selection, expr, access);
}


ExprResult analyzeSelectedMember(SemanticContext* context, MemberReceiver left, MemberSelection selection, ExprNode* expr, ClassMemberAccess access) {
    ResolvedMember member = selection.member;
    const char* name = expr->id;

    const char* type;
    if (access == MemberRead) {
        type = "getter";
    }
    else if (access == MemberCall) {
        type = "method";
    }
    else {
        type = "setter";
    }

    if (member.owner == NULL) {
        fprintf(stderr, "The %s '%s' isn't defined for the type '%s'.\n", type, name, left.owner->className);

        return (ExprResult){ExprFailed, NULL};
    }

    if (!checkMemberAccess(context->currentClass, member.owner, name)) {
        return (ExprResult){ExprFailed, NULL};
    }

    int isStatic = isStaticMember(member);

    if (left.type == ReceiverClass && !isStatic) {
        fprintf(stderr, "Instance member '%s' can't be accessed using static access.\n", name);

        return (ExprResult){ExprFailed, NULL};
    }

    if ((left.type == ReceiverInstance || left.type == ReceiverSuper) && isStatic) {
        fprintf(stderr, "The static %s '%s' can't be accessed through an instance. Try using the class '%s' to access the %s.\n", type, name, member.owner->className, type);

        return (ExprResult){ExprFailed, NULL};
    }

    if (left.type == ReceiverLocal && !isStaticMember(member) && !canUseThis(context)) {
        if (context->currentFunc == NULL || context->inSuperInitializer) {
            fprintf(stderr, "The instance member '%s' can't be accessed in an initializer. Try replacing the reference to the instance member with a different expression.\n", name);
        }
        else {
            fputs("Instance members can't be accessed from a static method. Try removing the reference to the instance member, or removing the keyword 'static' from the method.\n", stderr);
        }

        return (ExprResult){ExprFailed, NULL};
    }

    if (left.type == ReceiverSuper && isAbstractMember(member)) {
        fprintf(stderr, "The %s '%s' is always abstract in the supertype.\n", type, name);

        return (ExprResult){ExprFailed, NULL};
    }

    if (access == MemberWrite || access == MemberUpdate) {
        if (access == MemberUpdate && (member.field == NULL || member.field != selection.readMember.field)) {
            fprintf(stderr, "The property '%s' can't be uset with compound assignment or inc/dec.\n", name);

            return (ExprResult){ExprFailed, NULL};
        }

        if (member.field != NULL) {
            if (member.field->modifier != NoModifier) {
                fprintf(stderr, "'%s' can't be used as a setter because it's final. Try finding a different setter, or making '%s' non-final.\n", name, name);

                return (ExprResult){ExprFailed, NULL};
            }

            expr->semanticVar = member.field;

            return resolveVariableType(context, member.field);
        }

        SemanticFunc* setter = member.function;

        if (setter->type != SemanticSetter) {
            fprintf(stderr, "There isn't a setter named '%s' in class '%s'. Try correcting the name to reference an existing setter, or declare the setter.\n", name, left.owner->className);

            return (ExprResult){ExprFailed, NULL};
        }
        if (!setter->signatureValid) {
            return (ExprResult){ExprFailed, NULL};
        }

        SemanticParam* param = mapValueAt(&setter->parameters, 0);

        expr->semanticAccessor = setter;

        SemanticType* valueType = getMemberValueType(param->type, param->isListElement, left.valueType);

        ExprState state = valueType != NULL ? ExprTyped : ExprFailed;
        return (ExprResult){state, valueType};
    }

    if (access == MemberRead && member.field != NULL) {
        expr->semanticVar = member.field;
        return resolveVariableType(context, member.field);
    }

    SemanticFunc* func = member.function;

    if (access == MemberRead && func->type == SemanticGetter) {
        if (!func->signatureValid) {
            return (ExprResult){ExprFailed, NULL};
        }

        expr->semanticAccessor = func;

        SemanticType* resultType = getMemberValueType(func->returnType, func->returnsListElement, left.valueType);

        ExprState state = resultType != NULL ? ExprTyped : ExprFailed;
        return (ExprResult){state, resultType};
    }

    if (access == MemberCall && func != NULL && func->type == SemanticMethod) {
        if (!func->signatureValid) {
            return (ExprResult){ExprFailed, NULL};
        }

        ExprState state = bindCallArguments(context, func, expr->args, left.valueType, &expr->semanticCall);
        if (state != ExprTyped) {
            return (ExprResult){state, NULL};
        }

        SemanticType* resultType = getMemberValueType(func->returnType, func->returnsListElement, left.valueType);

        ExprState resultState = resultType != NULL ? ExprTyped : ExprFailed;
        return (ExprResult){resultState, resultType};
    }

    if (access == MemberCall) {
        fputs("The expression doesn't evaluate to a function, so it can't be invoked.\n", stderr);
    }
    else {
        fputs("Methods can't be used as values.\n", stderr);
    }

    return (ExprResult){ExprFailed, NULL};
}


ExprResult analyzeUpdateTarget(SemanticContext* context, ExprNode* target) {
    return analyzeAssignableTarget(context, target, MemberUpdate);
}


int canUseThis(SemanticContext* context) {
    return context->currentClass != NULL && context->currentFunc != NULL && !context->currentFunc->isStatic && !context->inSuperInitializer;
}


MemberSelection selectMember(MemberReceiver left, const char* name, ClassMemberAccess access) {
    ClassMemberAccess memberAccess = access == MemberUpdate ? MemberWrite : access;

    MemberSelection selection = {0};
    selection.member = findQualifiedMember(left, name, memberAccess);

    if (access == MemberUpdate || (access == MemberWrite && selection.member.owner == NULL)) {
        selection.readMember = findQualifiedMember(left, name, MemberRead);

        if (selection.member.owner == NULL) {
            selection.member = selection.readMember;
        }
    }

    return selection;
}


int tryAnalyzeLocalMember(SemanticContext* context, ExprNode* expr, ClassMemberAccess access, ExprResult* result) {
    if (context->currentClass == NULL) {
        return 0;
    }

    MemberReceiver left = {ExprTyped, context->currentClass, ReceiverLocal};
    MemberSelection selection = selectMember(left, expr->id, access);

    if(selection.member.owner == NULL) {
        return 0;
    }

    *result = analyzeSelectedMember(context, left, selection, expr, access);
    return 1;
}


int localMemberShadowsType(SemanticContext* context, const char* name) {
    if (context->currentClass == NULL) {
        return 0;
    }

    MemberReceiver left = {ExprTyped, context->currentClass, ReceiverLocal};
    return findQualifiedMember(left, name, MemberRead).owner != NULL;
}


int isInstancePropertyAccessor(ResolvedMember member, ClassMemberAccess access) {
    if (member.owner == NULL || isStaticMember(member)) {
        return 0;
    }

    SemanticFuncType type = access == MemberRead ? SemanticGetter : SemanticSetter;
    return member.field != NULL || member.function->type == type;
}


SemanticType* propertyAccessorType(ResolvedMember member, ClassMemberAccess access) {
    if (member.field != NULL) {
        return member.field->type;
    }

    SemanticFunc* accessor = member.function;
    if (!accessor->signatureValid) {
        return NULL;
    }

    if (access == MemberRead) {
        return accessor->returnType;
    }

    SemanticParam* param = mapValueAt(&accessor->parameters, 0);
    return param->type;
}


int checkPropertyOverride(SemanticClass* owner, const char* name, ClassMemberAccess access) {
    if (owner->parent == NULL || isPrivateMemberName(name)) {
        return 1;
    }

    ResolvedMember current = findDeclMember(owner, name, access);
    if(!isInstancePropertyAccessor(current, access)) {
        return 1;
    }

    MemberReceiver parent = {ExprTyped, owner->parent, ReceiverInstance};
    ResolvedMember parentMember = findQualifiedMember(parent, name, access);

    if (!isInstancePropertyAccessor(parentMember, access)) {
        return 1;
    }

    SemanticType* currentType = propertyAccessorType(current, access);
    SemanticType* parentType = propertyAccessorType(parentMember, access);

    if (currentType == NULL || parentType == NULL || currentType == parentType) {
        return 1;
    }

    fprintf(stderr, "'%s' of type '", name);
    printSemanticType(currentType);
    fprintf(stderr, "' isn't a valid override of '%s' of type '", name);
    printSemanticType(parentType);
    fputs("'.\n", stderr);

    return 0;
}


int checkAbstractAccessors(SemanticClass* owner, ClassMemberAccess access) {
    Map checked = {0};
    int success = 1;

    for (SemanticClass* current = owner; current != NULL && current->classDecl != NULL; current = current->parent) {
        if (current != owner && current->classDecl->classModifier != AbstractClassModifier) {
            break;
        }

        Map* accessors = access == MemberRead ? &current->getters : &current->setters;
        
        for (size_t i = 0; i < mapSize(accessors); i++) {
            SemanticFunc* currentAccessor = mapValueAt(accessors, i);

            if (currentAccessor->isStatic || isPrivateMemberName(currentAccessor->name) || currentAccessor->func->body != NULL || !mapInsert(&checked, currentAccessor->name, currentAccessor)) {
                continue;
            }

            MemberReceiver receiver = {ExprTyped, owner, ReceiverSuper};
            ResolvedMember implementation = findQualifiedMember(receiver, currentAccessor->name, access);

            if (isInstancePropertyAccessor(implementation, access) && !isAbstractMember(implementation)) {
                continue;
            }

            if (current == owner) {
                fprintf(stderr, "'%s' must have a method body because '%s' isn't abstract. Try making '%s' abstract, or adding a body to '%s'.\n", currentAccessor->name, current->className, current->className, currentAccessor->name);
                success = 0;
                continue;
            }

            const char* type = access == MemberRead ? "getter" : "setter";
            fprintf(stderr, "Missing concrete implementation of '%s %s.%s'. Try implementing the missing method, or make the class abstract.\n", type, current->className, currentAccessor->name);

            success = 0;
        }
    }

    mapFree(&checked);
    return success;
}


int checkExtendsMemberConflict(ResolvedMember member) {
    SemanticClass* owner = member.owner;

    const char* name = member.field != NULL ? member.field->varDecl->id : member.function->name;

    if (owner->parent == NULL || isPrivateMemberName(name)) {
        return 1;
    }

    MemberReceiver parent = {ExprTyped, owner->parent, ReceiverInstance};

    ResolvedMember parentRead = findQualifiedMember(parent, name, MemberRead);
    ResolvedMember parentWrite = findQualifiedMember(parent, name, MemberWrite);

    int hasRead = parentRead.owner != NULL && !isStaticMember(parentRead);
    int hasWrite = parentWrite.owner != NULL && !isStaticMember(parentWrite);

    if (isStaticMember(member)) {
        if (!hasRead && !hasWrite) {
            return 1;
        }

        SemanticClass* parentOwner = hasRead ? parentRead.owner : parentWrite.owner;

        fprintf(stderr, "Class '%s' can't define static member '%s' and have instance member '%s.%s' with the same name. Try renaming the member to a name that doesn't conflict.\n", owner->className, name, parentOwner->className, name);

        return 0;
    }

    int isMethod = member.function != NULL && member.function->type == SemanticMethod;
    int extendsMethod = hasRead && parentRead.function != NULL && parentRead.function->type == SemanticMethod;
    int extendsGetter = hasRead && !extendsMethod;

    if (isMethod && (extendsGetter || hasWrite)) {
        SemanticClass* parentOwner = extendsGetter ? parentRead.owner : parentWrite.owner;

        fprintf(stderr, "Class '%s' can't define method '%s' and have field '%s.%s' with the same name. Try converting the method to a getter, or renaming the method to a name that doesn't conflict.\n", owner->className, name, parentOwner->className, name);

        return 0;
    }

    if (!isMethod && extendsMethod) {
        fprintf(stderr, "Class '%s' can't define field '%s' and have method '%s.%s' with the same name. Try converting the getter to a method, or renaming the field to a name that doesn't conflict.\n", owner->className, name, parentRead.owner->className, name);

        return 0;
    }

    return 1;
}


int checkClassProperties(SemanticProgram* semantic) {
    int success = 1;

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* owner = mapValueAt(&semantic->classes, i);

        for (size_t j = 0; j < mapSize(&owner->fields); j++) {
            SemanticVar* field = mapValueAt(&owner->fields, j);
            const char* name = field->varDecl->id;

            success = checkPropertyOverride(owner, name, MemberRead) && success;

            if (field->modifier == NoModifier) {
                success = checkPropertyOverride(owner, name, MemberWrite) && success;
            }
        }

        for (size_t j = 0; j < mapSize(&owner->getters); j++) {
            SemanticFunc* getter = mapValueAt(&owner->getters, j);

            success = checkPropertyOverride(owner, getter->name, MemberRead) && success;
        }

        for (size_t j = 0; j < mapSize(&owner->setters); j++) {
            SemanticFunc* setter = mapValueAt(&owner->setters, j);

            success = checkPropertyOverride(owner, setter->name, MemberWrite) && success;
        }

        if (owner->classDecl->classModifier != AbstractClassModifier) {
            success = checkAbstractAccessors(owner, MemberRead) && success;
            success = checkAbstractAccessors(owner, MemberWrite) && success;
        }
    }

    return success;
}


int checkExtendsMemberConflictsInFuncMap(SemanticClass* owner, Map* functions) {
    int success = 1;

    for (size_t i = 0; i < mapSize(functions); i++) {
        SemanticFunc* func = mapValueAt(functions, i);

        ResolvedMember member = {owner, NULL, func};

        success = checkExtendsMemberConflict(member) && success;
    }

    return success;
}


int checkExtendsMemberConflicts(SemanticProgram* semantic) {
    int success = 1;

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* owner = mapValueAt(&semantic->classes, i);

        for (size_t j = 0; j < mapSize(&owner->fields); j++) {
            SemanticVar* field = mapValueAt(&owner->fields, j);
            ResolvedMember member = {owner, field, NULL};

            success = checkExtendsMemberConflict(member) && success;
        }

        success = checkExtendsMemberConflictsInFuncMap(owner, &owner->methods) && success;
        success = checkExtendsMemberConflictsInFuncMap(owner, &owner->getters) && success;
        success = checkExtendsMemberConflictsInFuncMap(owner, &owner->setters) && success;
    }

    return success;
}


void printNonConstExpr(int inConstContext) {
    if (inConstContext) {
        fputs("Const variables must be initialized with a constant value. Try changing the initializer to be a constant expression.\n", stderr);
    }
    else {
        fputs("The default value of an optional parameter must be constant.\n", stderr);
    }
}


int checkConstVariable(SemanticProgram* semantic, SemanticVar* var) {
    if (var->constCheckState == ConstChecking) {
        fputs("The compile-time constant expression depends on itself.\n", stderr);

        return 0;
    }

    if (var->constCheckState != ConstUnchecked) {
        return var->constCheckState == ConstValid;
    }

    var->constCheckState = ConstChecking;

    if (var->owner != NULL && !var->isStatic) {
        fputs("Only static fields can be declared as const. Try declaring the field as final, or adding the keyword 'static'.\n", stderr);

        var->constCheckState = ConstInvalid;
        return 0;
    }

    if (var->varDecl->init == NULL) {
        fprintf(stderr, "The constant '%s' must be initialized. Try adding an initialization to the declaration.\n", var->varDecl->id);

        var->constCheckState = ConstInvalid;
        return 0;
    }

    SemanticContext context = {0};
    context.semantic = semantic;
    context.currentClass = var->owner;

    int success = checkConstExpr(&context, var->varDecl->init, 1);

    var->constCheckState = success ? ConstValid : ConstInvalid;

    return success;
}


int isConstBinaryOperator(ExprNodeType type) {
    return getArithmeticOperator(type) != NULL || type == LessType || type == GreaterType || type == LEqType || type == GEqType || type == EqEqType || type == NEqType || type == LogAndType || type == LogOrType;
}


int checkConstRef(SemanticContext* context, ExprNode* expr, int inConstContext) {
    ResolvedMember member = {0};
    SemanticVar* var;

    if (expr->type == IdType) {
        LocalDeclaration* local = findLocal(context, expr->id);

        if (local != NULL) {
            if (!checkLocalDeclared(local, expr->id))
                return 0;

            if (local->modifer != ConstModifier) {
                printNonConstExpr(inConstContext);

                return 0;
            }

            return local->constCheckState == ConstValid;
        }

        if (context->currentClass != NULL) {
            MemberReceiver receiver = {ExprTyped, context->currentClass, ReceiverLocal};

            member = findQualifiedMember(receiver, expr->id, MemberRead);
        }

        if (member.owner == NULL) {
            var = mapGet(&context->semantic->globalVars, expr->id);
        }
        else {
            var = member.field;
        }
    }
    else {
        ExprNode* left = expr->left;

        if (left == NULL || left->type != IdType || left->insideParens) {
            printNonConstExpr(inConstContext);
            return 0;
        }

        SemanticClass* owner = findConstructorClass(context, left->id);

        if (owner == NULL){
            printNonConstExpr(inConstContext);
            return 0;
        }

        member = findDeclMember(owner, expr->id, MemberRead);
        var = member.field;
    }

    if (var == NULL || (var->owner != NULL && !var->isStatic)) {
        printNonConstExpr(inConstContext);
        return 0;
    }

    if (var->owner != NULL && isPrivateMemberName(expr->id) && var->owner != context->currentClass) {
        return 0;
    }

    if (var->modifier != ConstModifier) {
        printNonConstExpr(inConstContext);
        return 0;
    }

    return checkConstVariable(context->semantic, var);
}


int checkConstExpr(SemanticContext* context, ExprNode* expr, int inConstContext) {
    if (expr == NULL) {
        printNonConstExpr(inConstContext);
        return 0;
    }

    ExprNodeType type = expr->type;

    if (type == IntType || type == DoubleType || type == BoolType || type == StringType || type == NullType) {
        return 1;
    }

    if (type == IdType || type == AccessFieldType) {
        return checkConstRef(context, expr, inConstContext);
    }

    if (type == ListLiteralType) {
        if (!inConstContext) {
            printNonConstExpr(inConstContext);
            return 0;            
        }

        for (ExprNode* exprNode = expr->left; exprNode != NULL; exprNode = exprNode->next) {
            if (!checkConstExpr(context, exprNode, 1)) {
                return 0;
            }
        }

        return 1;
    }

    if (type == UminusType || type == NotType) {
        return checkConstExpr(context, expr->right, inConstContext);
    }

    if (type == TernaryOperatorType) {
        return checkConstExpr(context, expr->left, inConstContext) && checkConstExpr(context, expr->center, inConstContext) && checkConstExpr(context, expr->right, inConstContext);
    }

    if (isConstBinaryOperator(type)) {
        return checkConstExpr(context, expr->left, inConstContext) && checkConstExpr(context, expr->right, inConstContext);
    }

    if (type == IsType || type == NIsType || type == AsType) {
        return checkConstExpr(context, expr->left, inConstContext);
    }

    printNonConstExpr(inConstContext);
    return 0;   
}


int checkConstDeclInMap(SemanticProgram* semantic, Map* vars) {
    int success = 1;

    for (size_t i = 0; i < mapSize(vars); i++) {
        SemanticVar* var = mapValueAt(vars, i);

        if (var->modifier == ConstModifier && !checkConstVariable(semantic, var)) {
            success = 0;
        }
    }

    return success;
}


int checkConstDeclarations(SemanticProgram* semantic) {
    int success = checkConstDeclInMap(semantic, &semantic->globalVars);

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* owner = mapValueAt(&semantic->classes, i);

        success = checkConstDeclInMap(semantic, &owner->fields) && success;
    }

    return success;
}


int checkParameterDefaults(SemanticProgram* semantic, SemanticFunc* func) {
    if (func == NULL) {
        return 1;
    }

    int success = 1;

    SemanticContext context = {0};
    context.semantic = semantic;
    context.currentClass = func->owner;

    for (size_t i = 0; i < mapSize(&func->parameters); i++) {
        SemanticParam* param = mapValueAt(&func->parameters, i);

        ExprNode* value = param->paramNode->defaultValue;

        if (value == NULL || param->type == NULL) {
            continue;
        }

        ExprResult result = analyzeValueExpr(&context, value, param->type);

        if (result.state == ExprFailed) {
            success = 0;
            continue;
        }

        if (!checkConstExpr(&context, value, 0)) {
            success = 0;
            continue;
        }

        if (result.state == ExprDeferred) {
            fputs("ExprDeferred in checkParameterDefaults", stderr);

            success = 0;
            continue;            
        }

        if (checkAssignable(&context, result.type, param->type) != ExprTyped) {
            fputs("A value of type '", stderr);
            printSemanticType(result.type);
            fputs("' can't be assigned to a variable of type '", stderr);
            printSemanticType(param->type);
            fputs("'. Try changing the type of the variable, or casting the right-hand type to '", stderr);
            printSemanticType(param->type);
            fputs("'.\n", stderr);

            success = 0;
        }
    }

    return success;
}


int checkParameterDefaultsInMap(SemanticProgram* semantic, Map* functions) {
    int success = 1;
    
    for (size_t i = 0; i < mapSize(functions); i++) {
        SemanticFunc* func = mapValueAt(functions, i);

        success = checkParameterDefaults(semantic, func) && success;
    }

    return success;
}


int checkAllParameterDefaults(SemanticProgram* semantic) {
    int success = checkParameterDefaultsInMap(semantic, &semantic->functions);

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* owner = mapValueAt(&semantic->classes, i);

        success = checkParameterDefaultsInMap(semantic, &owner->methods) && success;
        success = checkParameterDefaultsInMap(semantic, &owner->namedConstructors) && success;
        success = checkParameterDefaults(semantic, owner->unnamedConstructor) && success;
    }

    return success;
}


int compareNamedParams(const void* left, const void* right) {
    ParamNode* const* a = left;
    ParamNode* const* b = right;

    return strcmp((*a)->id, (*b)->id);
}


SemanticFunc* findMainFunction(SemanticProgram* semantic) {
    SemanticFunc* mainFunc = mapGet(&semantic->functions, "main");

    if (mainFunc == NULL) {
        fputs("Error: entryPointLibrary.main is not a function.\n", stderr);
        return NULL;
    }

    if (!mainFunc->signatureValid) {
        return NULL;
    }

    if (mainFunc->returnType->type != SemanticTypeVoid) {
        fputs("The return type of 'main' must be 'void'.\n", stderr);
        return NULL;
    }

    size_t count = mapSize(&mainFunc->parameters);

    if (count == 0) {
        return mainFunc;
    }

    if (count == 1) {
        SemanticParam* param = mapValueAt(&mainFunc->parameters, 0);

        if (param->paramNode->paramType == RequiredPositionalType && getListElementType(param->type) == getPrimitiveType(semantic, SemanticTypeString)) {
            return mainFunc;
        }
    }

    fputs("The 'main' function must either have no parameters or have a single parameter of type 'List<String>'.\n", stderr);

    return NULL;
}








// вспомогательный функции работы с классами dart

int registerBaseClass(SemanticProgram* semantic) {
    struct {
        char* name;
        char* classJvmName;
        char* parentName;
        SemanticTypeEnum type;
    } classes[8] = {
        {"Object", "dart_objects/DartObject", NULL, SemanticTypeClass},
        {"num", "dart_objects/DartNum", "Object", SemanticTypeClass},
        {"int", "dart_objects/DartInt", "num", SemanticTypeInt},
        {"double", "dart_objects/DartDouble", "num", SemanticTypeDouble},
        {"bool", "dart_objects/DartBool", "Object", SemanticTypeBool},
        {"String", "dart_objects/DartString", "Object", SemanticTypeString},
        {"List", "dart_objects/DartList", "Object", SemanticTypeArray},
        {"Null", "dart_objects/DartObject", "Object", SemanticTypeNull},
    };

    for (int i = 0; i < 8; i++) {
        SemanticClass* class = calloc(1, sizeof(SemanticClass));

        if (class == NULL)
            return 0;

        class->className = classes[i].name;
        class->classJvmName = classes[i].classJvmName;
        class->instanceType = classes[i].type;

        if (classes[i].parentName != NULL)
            class->parent = mapGet(&semantic->baseClasses, classes[i].parentName);

        if (!mapInsert(&semantic->baseClasses, classes[i].name, class)) {
            free(class);
            return 0;
        }
    }

    return 1;
}


int registerBaseFunc(SemanticProgram* semantic, BaseFuncSpec* spec) {
    Map* functions;

    switch (spec->funcType) {
        case SemanticFunction:
            functions = &semantic->baseFunctions;
            break;
        case SemanticMethod:
            functions = &spec->owner->methods;
            break;
        case SemanticGetter:
            functions = &spec->owner->getters;
            break;
        case SemanticSetter:
            functions = &spec->owner->setters;
            break;
        default:
            return 0;
    }

    SemanticFunc* func = calloc(1, sizeof(SemanticFunc));

    if (func == NULL) {
        return 0;
    }

    func->owner = spec->owner;
    func->type = spec->funcType;
    func->name = spec->name;
    func->returnType = spec->returnType;
    func->isStatic = spec->funcType == SemanticFunction;
    func->returnsListElement = spec->returnsListElement;

    func->jvmName = spec->jvmName != NULL ? spec->jvmName : spec->name;
    func->jvmOwnerName = spec->jvmOwnerName != NULL ? spec->jvmOwnerName : spec->owner->classJvmName;
    func->jvmDescriptor = spec->jvmDescriptor;

    for (size_t i = 0; i < sizeof(spec->params) / sizeof(spec->params[0]); i++) {
        BaseParamSpec* paramSpec = &spec->params[i];

        if (paramSpec->name == NULL) {
            break;
        }

        SemanticParam* param = calloc(1, sizeof(SemanticParam));

        if (param == NULL) {
            return 0;
        }

        param->paramNode = createParam(NULL, paramSpec->name, paramSpec->paramType, paramSpec->defaultValue);

        param->type = paramSpec->type;
        param->isListElement = paramSpec->isListElement;

        if (!mapInsert(&func->parameters, paramSpec->name, param)) {
            return 0;
        }
    }

    func->signatureValid = 1;

    return mapInsert(functions, func->name, func);
}


int registerBaseDoubleFields(SemanticProgram* semantic) {
    SemanticClass* owner = mapGet(&semantic->baseClasses, "double");

    SemanticType* type = getPrimitiveType(semantic, SemanticTypeDouble);

    char* names[] = {"infinity", "negativeInfinity", "maxFinite", "minPositive", "nan"};

    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        SemanticVar* var = calloc(1, sizeof(SemanticVar));

        if (var == NULL) {
            return 0;
        }

        var->varDecl = createVarDeclarator(names[i], NULL);
        var->owner = owner;
        var->isStatic = 1;
        var->modifier = ConstModifier;

        var->type = type;
        var->typeState = VarTypeResolved;

        var->constCheckState = ConstValid;

        var->jvmDescriptor = "D";
        var->jvmOwnerName = owner->classJvmName;

        if (!mapInsert(&owner->fields, names[i], var)) {
            return 0;
        }
    }

    return 1;
}


int registerBaseMembers(SemanticProgram* semantic) {
    SemanticClass* objectClass = mapGet(&semantic->baseClasses, "Object");
    SemanticClass* numClass = mapGet(&semantic->baseClasses, "num");
    SemanticClass* intClass = mapGet(&semantic->baseClasses, "int");
    SemanticClass* doubleClass = mapGet(&semantic->baseClasses, "double");
    SemanticClass* stringClass = mapGet(&semantic->baseClasses, "String");
    SemanticClass* listClass = mapGet(&semantic->baseClasses, "List");

    SemanticType* objectType = getSemanticType(semantic, SemanticTypeClass, objectClass, NULL);
    SemanticType* numType = getSemanticType(semantic, SemanticTypeClass, numClass, NULL);
    SemanticType* intType = getPrimitiveType(semantic, SemanticTypeInt);
    SemanticType* doubleType = getPrimitiveType(semantic, SemanticTypeDouble);
    SemanticType* boolType = getPrimitiveType(semantic, SemanticTypeBool);
    SemanticType* stringType = getPrimitiveType(semantic, SemanticTypeString);
    SemanticType* voidType = getSemanticType(semantic, SemanticTypeVoid, NULL, NULL);

    BaseFuncSpec functions[] = {
        {
            .owner = NULL,
            .funcType = SemanticFunction,
            .name = "print",
            .returnType = voidType,
            .jvmOwnerName = "dart_objects/DartConsoleIO",
            .params = {{.name = "object", .type = objectType, .paramType = RequiredPositionalType}}
        },


        {
            .owner = objectClass,
            .funcType = SemanticMethod,
            .name = "toString",
            .returnType = stringType,
            .jvmName = "dartToString"
        },

        {
            .owner = objectClass,
            .funcType = SemanticGetter,
            .name = "hashCode",
            .returnType = intType,
            .jvmName = "dartHashCode"
        },


        {
            .owner = numClass,
            .funcType = SemanticMethod,
            .name = "toInt",
            .returnType = intType
        },

        {
            .owner = numClass,
            .funcType = SemanticMethod,
            .name = "toDouble",
            .returnType = doubleType
        },

        {
            .owner = numClass,
            .funcType = SemanticMethod,
            .name = "abs",
            .returnType = numType
        },

        {
            .owner = numClass,
            .funcType = SemanticMethod,
            .name = "compareTo",
            .returnType = intType,
            .params = {{.name = "other", .type = numType, .paramType = RequiredPositionalType}}
        },

        {
            .owner = numClass,
            .funcType = SemanticGetter,
            .name = "isFinite",
            .returnType = boolType
        },

        {
            .owner = numClass,
            .funcType = SemanticGetter,
            .name = "isInfinite",
            .returnType = boolType
        },

        {
            .owner = numClass,
            .funcType = SemanticGetter,
            .name = "isNaN",
            .returnType = boolType
        },

        {
            .owner = numClass,
            .funcType = SemanticGetter,
            .name = "isNegative",
            .returnType = boolType
        },


        {
            .owner = intClass,
            .funcType = SemanticMethod,
            .name = "abs",
            .returnType = intType,
            .jvmOwnerName = "dart_objects/DartNum",
            .jvmDescriptor = "()Ldart_objects/DartNum;"
        },

        {
            .owner = doubleClass,
            .funcType = SemanticMethod,
            .name = "abs",
            .returnType = doubleType,
            .jvmOwnerName = "dart_objects/DartNum",
            .jvmDescriptor = "()Ldart_objects/DartNum;"
        },


        {
            .owner = intClass,
            .funcType = SemanticGetter,
            .name = "isEven",
            .returnType = boolType
        },

        {
            .owner = intClass,
            .funcType = SemanticGetter,
            .name = "isOdd",
            .returnType = boolType
        },


        {
            .owner = stringClass,
            .funcType = SemanticGetter,
            .name = "length",
            .returnType = intType
        },

        {
            .owner = stringClass,
            .funcType = SemanticGetter,
            .name = "isEmpty",
            .returnType = boolType
        },

        {
            .owner = stringClass,
            .funcType = SemanticGetter,
            .name = "isNotEmpty",
            .returnType = boolType
        },

        {
            .owner = stringClass,
            .funcType = SemanticMethod,
            .name = "indexOf",
            .returnType = intType,
            .params = {
                {.name = "pattern", .type = stringType, .paramType = RequiredPositionalType},
                {.name = "start", .type = intType, .paramType = OptionalPositionType, .defaultValue = createIntExpr(0)}
            }
        },

        {
            .owner = stringClass,
            .funcType = SemanticMethod,
            .name = "lastIndexOf",
            .returnType = intType,
            .params = {
                {.name = "pattern", .type = stringType, .paramType = RequiredPositionalType},
                {.name = "start", .type = intType, .paramType = OptionalPositionType}
            }
        },

        {
            .owner = stringClass,
            .funcType = SemanticMethod,
            .name = "replaceAll",
            .returnType = stringType,
            .params = {
                {.name = "from", .type = stringType, .paramType = RequiredPositionalType},
                {.name = "replace", .type = stringType, .paramType = RequiredPositionalType}
            }
        },

        {
            .owner = stringClass,
            .funcType = SemanticMethod,
            .name = "toLowerCase",
            .returnType = stringType
        },

        {
            .owner = stringClass,
            .funcType = SemanticMethod,
            .name = "toUpperCase",
            .returnType = stringType
        },

        {
            .owner = stringClass,
            .funcType = SemanticMethod,
            .name = "trim",
            .returnType = stringType
        },


        {
            .owner = listClass,
            .funcType = SemanticGetter,
            .name = "length",
            .returnType = intType
        },

        {
            .owner = listClass,
            .funcType = SemanticSetter,
            .name = "length",
            .returnType = voidType,
            .jvmName = "setLength",
            .params = {{.name = "value", .type = intType, .paramType = RequiredPositionalType}}
        },

        {
            .owner = listClass,
            .funcType = SemanticGetter,
            .name = "isEmpty",
            .returnType = boolType
        },

        {
            .owner = listClass,
            .funcType = SemanticGetter,
            .name = "isNotEmpty",
            .returnType = boolType
        },

        {
            .owner = listClass,
            .funcType = SemanticGetter,
            .name = "first",
            .returnType = objectType,
            .returnsListElement = 1
        },

        {
            .owner = listClass,
            .funcType = SemanticGetter,
            .name = "last",
            .returnType = objectType,
            .returnsListElement = 1
        },

        {
            .owner = listClass,
            .funcType = SemanticSetter,
            .name = "first",
            .returnType = voidType,
            .jvmName = "setFirst",
            .params = {{.name = "value", .type = objectType, .paramType = RequiredPositionalType, .isListElement = 1}}
        },

        {
            .owner = listClass,
            .funcType = SemanticSetter,
            .name = "last",
            .returnType = voidType,
            .jvmName = "setLast",
            .params = {{.name = "value", .type = objectType, .paramType = RequiredPositionalType, .isListElement = 1}}
        },

        {
            .owner = listClass,
            .funcType = SemanticMethod,
            .name = "add",
            .returnType = voidType,
            .params = {{.name = "value", .type = objectType, .paramType = RequiredPositionalType, .isListElement = 1}}
        },

        {
            .owner = listClass,
            .funcType = SemanticMethod,
            .name = "clear",
            .returnType = voidType
        },

        {
            .owner = listClass,
            .funcType = SemanticMethod,
            .name = "removeAt",
            .returnType = objectType,
            .returnsListElement = 1,
            .params = {{.name = "index", .type = intType, .paramType = RequiredPositionalType}}
        },

        {
            .owner = listClass,
            .funcType = SemanticMethod,
            .name = "removeLast",
            .returnType = objectType,
            .returnsListElement = 1
        }
    };

    for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); i++) {
        if (!registerBaseFunc(semantic, &functions[i])) {
            return 0;
        } 
    }

    return registerBaseDoubleFields(semantic);
}


char* getDescriptor(SemanticType* type) {
    if (type == NULL)
        return NULL;

    if (type->type == SemanticTypeVoid)
        return strdup("V");

    if (type->semanticClass == NULL || type->semanticClass->classJvmName == NULL)
        return NULL;

    char* name = type->semanticClass->classJvmName;
    int size = strlen(name) + 3;
    char* descriptor = malloc(size);

    snprintf(descriptor, size, "L%s;", name);

    return descriptor;    
}


int prepareClassFields(SemanticClass* owner) {
    for (size_t i = 0; i < mapSize(&owner->fields); i++) {
        SemanticVar* field = mapValueAt(&owner->fields, i);

        field->jvmOwnerName = owner->classJvmName;

        if (field->jvmDescriptor == NULL) {
            field->jvmDescriptor = getDescriptor(field->type);
        }

        if (field->jvmDescriptor == NULL) {
            return 0;
        }
    }

    return 1;
}


// Необязательный ли параметр
int isOptionalParameter(SemanticParam* param) {
    ParamType type = param->paramNode->paramType;

    return type == OptionalPositionType || type == OptionalNamedType;
}


// Создание jvm-имени
const char* getUserJvmName(SemanticFuncType type, const char* name, int isStatic) {
    if (type == SemanticConstructor) {
        return "<init>";
    }

    if (type == SemanticFunction && strcmp(name, "main") == 0) {
        return "main";
    }

    if (!isStatic && type == SemanticMethod && strcmp(name, "toString") == 0) {
        return "dartToString";
    }

    if (!isStatic && type == SemanticGetter && strcmp(name, "hashCode") == 0) {
        return "dartHashCode";
    }

    const char* prefix;

    if (type == SemanticGetter) {
        prefix = isStatic ? "^sget$" : "^get$";
    }
    else if (type == SemanticSetter) {
        prefix = isStatic ? "^sset$" : "^set$";
    }
    else {
        prefix = isStatic ? "^s$" : "^m$";
    }

    size_t size = strlen(prefix) + strlen(name) + 1;
    char* jvmName = malloc(size);

    snprintf(jvmName, size, "%s%s", prefix, name);

    return jvmName;
}


// Создание полного дескриптора функции
char* getFunctionDescriptor(SemanticFunc* func, size_t paramCount) {
    size_t additional = func->jvmOptionalCount + func->jvmConstructorMarkers;

    char* parts[256];
    size_t count = 0;

    size_t size = additional + 3;

    while (count <= paramCount) {
        SemanticType* type;

        if (count < paramCount) {
            SemanticParam* param = mapValueAt(&func->parameters, count);

            type = param->type;
        }
        else {
            type = func->returnType;
        }

        parts[count] = getDescriptor(type);

        if (parts[count] == NULL) {
            break;
        }

        size += strlen(parts[count]);

        count++;
    }

    char* descriptor = NULL;

    if (count == paramCount + 1) {
        descriptor = malloc(size);

        char* p = descriptor;
        *p++ = '(';
        
        for (size_t i = 0; i < paramCount; i++) {
            size_t len = strlen(parts[i]);

            memcpy(p, parts[i], len);
            p += len;
        }

        memset(p, 'Z', func->jvmOptionalCount);
        p += func->jvmOptionalCount;

        memset(p, 'I', func->jvmConstructorMarkers);
        p += func->jvmConstructorMarkers;

        *p++ = ')';

        strcpy(p, parts[paramCount]);
    }

    return descriptor;
}


// Подготовка пользовательских функций
int prepareUserFunctionSignature(SemanticClass* owner, SemanticFunc* func) {
    func->jvmOwnerName = owner->classJvmName;
    func->jvmName = getUserJvmName(func->type, func->name, func->isStatic);

    if (func->jvmName == NULL) {
        return 0;
    }

    size_t count = mapSize(&func->parameters);
    size_t optionalCount = 0;

    for (size_t i = 0; i < count; i++) {
        SemanticParam* param = mapValueAt(&func->parameters, i);

        if (isOptionalParameter(param)) {
            optionalCount++;
        }
    }

    func->jvmOptionalCount = optionalCount;
    func->jvmDescriptor = getFunctionDescriptor(func, count);

    return func->jvmDescriptor != NULL;
}


// Подготовка встроенных функций
int prepareBuiltInFunction(SemanticFunc* func) {
    if (func->type == SemanticConstructor) {
        func->jvmName = "<init>";
        func->jvmOwnerName = func->owner->classJvmName;
    }

    size_t count = mapSize(&func->parameters);

    for (size_t i = 0; i < count; i++) {
        SemanticParam* param = mapValueAt(&func->parameters, i);

        param->jvmPresenceSlot = -1;
    }

    if (func->jvmDescriptor == NULL) {
        func->jvmDescriptor = getFunctionDescriptor(func, count);
    }

    if (func->jvmDescriptor == NULL) {
        return 0;
    }

    if (count > 0) {
        SemanticParam* last = mapValueAt(&func->parameters, count - 1);

        if (last->paramNode->paramType == OptionalPositionType) {
            func->jvmShortDescriptor = getFunctionDescriptor(func, count - 1);

            if (func->jvmShortDescriptor == NULL) {
                return 0;
            }
        }
    }

    return 1;
}


// Выбор дескриптора конкретного вызова
const char* getCallJvmDescriptor(SemanticCall* call) {
    SemanticFunc* target = call->target;

    if (target->jvmShortDescriptor != NULL) {
        size_t count = mapSize(&target->parameters);

        if (call->argsByParam[count - 1] == NULL) {
            return target->jvmShortDescriptor;
        }
    }

    return target->jvmDescriptor;
}


// Обработка мапы функций
int prepareFunctionMap(SemanticClass* owner, Map* functions, int builtIn) {
    for (size_t i = 0; i < mapSize(functions); i++) {
        SemanticFunc* func = mapValueAt(functions, i);

        if (builtIn) {
            if (!prepareBuiltInFunction(func)) {
                return 0;
            }
        }
        else {
            if (!prepareUserFunctionSignature(owner, func) || !assignLocalSlots(func)) {
                return 0;
            }
        }
    }

    return 1;
}


// Проверка уникальности дескриптора у конструкторов
int isConstructorDescriptorUsed(SemanticClass* owner, size_t checkedBefore, const char* descriptor) {
    SemanticFunc* unnamedConstructor = owner->unnamedConstructor;

    if (unnamedConstructor != NULL && strcmp(unnamedConstructor->jvmDescriptor, descriptor) == 0) {
        return 1;
    }

    for (size_t i = 0; i < checkedBefore; i++) {
        SemanticFunc* namedConstructor = mapValueAt(&owner->namedConstructors, i);

        if (strcmp(namedConstructor->jvmDescriptor, descriptor) == 0) {
            return 1;
        }
    }

    return 0;
}


// Подготовка кострукторов класса
int prepareClassConstructors(SemanticClass* owner) {
    SemanticFunc* unnamedConstructor = owner->unnamedConstructor;

    if (unnamedConstructor != NULL && (!prepareUserFunctionSignature(owner, unnamedConstructor) || !assignLocalSlots(unnamedConstructor))) {
        return 0;
    }

    for (size_t i = 0; i < mapSize(&owner->namedConstructors); i++) {
        SemanticFunc* namedConstructor = mapValueAt(&owner->namedConstructors, i);

        if (!prepareUserFunctionSignature(owner, namedConstructor)) {
            return 0;
        }

        while (isConstructorDescriptorUsed(owner, i, namedConstructor->jvmDescriptor)) {
            namedConstructor->jvmConstructorMarkers++;

            namedConstructor->jvmDescriptor = getFunctionDescriptor(namedConstructor, mapSize(&namedConstructor->parameters));

            if (namedConstructor->jvmDescriptor == NULL) {
                return 0;
            }
        }

        if (!assignLocalSlots(namedConstructor)) {
            return 0;
        }
    }

    return 1;
}


// Общая подготовка функций пользовательских классов
int prepareClassFunctions(SemanticClass* owner) {
    return prepareFunctionMap(owner, &owner->methods, 0) && prepareFunctionMap(owner, &owner->getters, 0) && prepareFunctionMap(owner, &owner->setters, 0) && prepareClassConstructors(owner);
}


// Общая подготовка встроенных функций и классов
int prepareBaseFunctions(SemanticProgram* semantic) {
    if (!prepareFunctionMap(NULL, &semantic->baseFunctions, 1)) {
        return 0;
    }

    for (size_t i = 0; i < mapSize(&semantic->baseClasses); i++) {
        SemanticClass* owner = mapValueAt(&semantic->baseClasses, i);

        if (!prepareFunctionMap(owner, &owner->methods, 1) || !prepareFunctionMap(owner, &owner->getters, 1) || !prepareFunctionMap(owner, &owner->setters, 1)) {
            return 0;
        }

        if (owner->unnamedConstructor != NULL && !prepareBuiltInFunction(owner->unnamedConstructor)) {
            return 0;
        }
    }

    return 1;
}


// Создание служебного SemanticFunc
SemanticFunc* createGeneratedFunction(SemanticClass* owner, const char* name, SemanticFuncType type, SemanticType* returnType, int isStatic) {
    SemanticFunc* func = calloc(1, sizeof(SemanticFunc));

    func->owner = owner;
    func->name = name;
    func->type = type;
    func->returnType = returnType;
    func->isStatic = isStatic;
    func->signatureValid = 1;

    func->jvmOwnerName = owner->classJvmName;

    return func;
}


// Создание геттера или сеттера по умолчанию
SemanticFunc* createDefaultAccessor(SemanticProgram* semantic, SemanticVar* field, SemanticFuncType type) {
    SemanticType* returnType = type == SemanticSetter ? getSemanticType(semantic, SemanticTypeVoid, NULL, NULL) : field->type;

    SemanticFunc* func = createGeneratedFunction(field->owner, field->varDecl->id, type, returnType, 0);

    if (func == NULL) {
        return NULL;
    }

    func->accessField = field;

    if (type == SemanticSetter) {
        SemanticParam* param = calloc(1, sizeof(SemanticParam));
        LocalDeclaration* local = calloc(1, sizeof(LocalDeclaration));

        param->paramNode = createParam(NULL, "value", RequiredPositionalType, NULL);

        param->type = field->type;
        param->local = local;

        local->name = "value";
        local->type = field->type;
        local->isDeclared = 1;

        if (!mapInsert(&func->parameters, "value", param)) {
            return NULL;
        }

        arrput(func->locals, local);
    }

    if (!prepareUserFunctionSignature(field->owner, func) || !assignLocalSlots(func)) {
        return NULL;
    }

    return func;
}


// Подготовка всех неявных геттеров и сеттеров
int prepareDefaultAccessors(SemanticProgram* semantic, SemanticClass* owner) {
    for (size_t i = 0; i < mapSize(&owner->fields); i++) {
        SemanticVar* field = mapValueAt(&owner->fields, i);

        if (field->isStatic) {
            continue;
        }

        field->defaultGetter = createDefaultAccessor(semantic, field, SemanticGetter);

        if (field->defaultGetter == NULL) {
            return 0;
        }

        arrput(owner->jvmMethods, field->defaultGetter);

        if (field->modifier == NoModifier) {
            field->defaultSetter = createDefaultAccessor(semantic, field, SemanticSetter);

            if (field->defaultSetter == NULL) {
                return 0;
            }

            arrput(owner->jvmMethods, field->defaultSetter);
        }
    }

    return 1;
}


// Создание метода инициализации статических полей
int prepareClassInitializer(SemanticProgram* semantic, SemanticClass* owner) {
    for (size_t i = 0; i < mapSize(&owner->fields); i++) {
        SemanticVar* field = mapValueAt(&owner->fields, i);

        if (!field->isStatic || field->varDecl->init == NULL) {
            continue;
        }

        SemanticType* voidType = getSemanticType(semantic, SemanticTypeVoid, NULL, NULL);

        SemanticFunc* func = createGeneratedFunction(owner, "<clinit>", SemanticClassInitializer, voidType, 1);

        if (func == NULL) {
            return 0;
        }

        func->jvmName = "<clinit>";
        func->jvmDescriptor = "()V";

        arrput(owner->jvmMethods, func);

        return 1;
    }

    return 1;
}


// Подготовка точки входа для jvm
int prepareEntryPoint(SemanticClass* mainClass, SemanticFunc* mainFunc) {
    SemanticFunc* entry = createGeneratedFunction(mainClass, "main", SemanticMainFunction, mainFunc->returnType, 1);

    if (entry == NULL) {
        return 0;
    }

    entry->mainFunction = mainFunc;

    entry->jvmName = "main";
    entry->jvmDescriptor = "([Ljava/lang/String;)V";

    entry->maxLocals = mapSize(&mainFunc->parameters) == 0 ? 1 : 3;

    arrput(mainClass->jvmMethods, entry);

    return 1;
}


// Проверка возможности пропуска абстрактного объявления
int canSkipAbstractDeclaration(SemanticFunc* func) {
    if (func->owner == NULL || func->owner->parent == NULL || func->isStatic || func->func == NULL || func->func->body != NULL) {
        return 0;
    }

    MemberReceiver receiver = {ExprTyped, func->owner->parent, ReceiverSuper};

    ClassMemberAccess access = MemberRead;

    if (func->type == SemanticSetter) {
        access = MemberWrite;
    }
    else if (func->type == SemanticMethod) {
        access = MemberCall;
    }

    ResolvedMember parentMember = findQualifiedMember(receiver, func->name, access);

    return parentMember.owner != NULL && !isStaticMember(parentMember) && !isAbstractMember(parentMember);
}


// Добавление функций из мапы в список jvm-методов класса
void addJvmFunctionMap(SemanticClass* owner, Map* functions) {
    for (size_t i = 0; i < mapSize(functions); i++) {
        SemanticFunc* func = mapValueAt(functions, i);

        if (!canSkipAbstractDeclaration(func)) {
            arrput(owner->jvmMethods, func);
        }
    }
}


// Создание полного списка jvm-методов класса
int prepareClassJvmMethods(SemanticProgram* semantic, SemanticClass* owner) {
    addJvmFunctionMap(owner, &owner->methods);
    addJvmFunctionMap(owner, &owner->getters);
    addJvmFunctionMap(owner, &owner->setters);

    if (owner->unnamedConstructor != NULL) {
        arrput(owner->jvmMethods, owner->unnamedConstructor);
    }

    addJvmFunctionMap(owner, &owner->namedConstructors);

    return prepareDefaultAccessors(semantic, owner) && prepareClassInitializer(semantic, owner);
}


// Подготовка констант точки входа (main(String[] args))
int prepareMainEntryConstants(SemanticProgram* semantic, ConstantsTable* table, SemanticFunc* entry) {
    SemanticFunc* mainFunc = entry->mainFunction;
    MainFuncConstants* refs = &entry->mainFuncConstants;

    refs->mainMethodConstNum = addMref_CT(table, mainFunc->jvmOwnerName, mainFunc->jvmName, mainFunc->jvmDescriptor);

    if (mapSize(&mainFunc->parameters) == 0) {
        return 1;
    }

    SemanticClass* listClass = mapGet(&semantic->baseClasses, "List");
    SemanticClass* stringClass = mapGet(&semantic->baseClasses, "String");

    if (listClass == NULL || stringClass == NULL) {
        return 0;
    }

    SemanticFunc* addMethod = mapGet(&listClass->methods, "add");

    if (addMethod == NULL) {
        return 0;
    }

    refs->listClassConstNum = addClass_CT(table, listClass->classJvmName);
    refs->stringClassConstNum = addClass_CT(table, stringClass->classJvmName);

    refs->listConstructorConstNum = addMref_CT(table, listClass->classJvmName, "<init>", "(Ljava/lang/Class;I)V");
    refs->stringConstructorConstNum = addMref_CT(table, stringClass->classJvmName, "<init>", "(Ljava/lang/String;)V");

    refs->listAddConstNum = addMref_CT(table, addMethod->jvmOwnerName, addMethod->jvmName,  addMethod->jvmDescriptor);

    return 1;
}


// Подготовка констант методов
int prepareMethodConstants(SemanticProgram* semantic, ConstantsTable* table, SemanticFunc* func) {
    func->nameConstNum = addUtf8_CT(table, func->jvmName);
    func->descriptorConstNum = addUtf8_CT(table, func->jvmDescriptor);

    if (func->type == SemanticConstructor) {
        SemanticCall* call = func->superCall;

        if (call == NULL || call->target == NULL) {
            return 0;
        }

        func->parentConstructorConstNum = addMref_CT(table, call->target->jvmOwnerName, call->target->jvmName, getCallJvmDescriptor(call));
    }
    else if (func->type == SemanticMainFunction) {
        return prepareMainEntryConstants(semantic, table, func);
    }

    return 1;
}


// Подготовка индексов констант классов-оболочек
void prepareDefaultConstants(ConstantsTable* table, ExprNode* expr, const char* className, const char* descriptor) {
    expr->classConstNum = addClass_CT(table, className);
    expr->constructConstNum = addMref_CT(table, className, "<init>", descriptor);
}


// Возврат имени jvm-метода арифметических операций
const char* getJvmArithmeticName(ExprNodeType type) {
    if (type == AddType || type == AddAssignType || type == IncPrefixType || type == IncPostfixType) {
        return "add";
    }
    else if (type == MinusType || type == SubAssignType || type == DecPrefixType || type == DecPostfixType) {
        return "sub";
    }
    else if (type == MulType || type == MulAssignType) {
        return "mul";
    }
    else if (type == DivType || type == DivAssignType) {
        return "div";
    }
    else if (type == ModType || type == ModAssignType) {
        return "mod";
    }
    else if (type == IntDivType || type == IntDivAssignType) {
        return "intDiv";
    }
    else if (type == UminusType) {
        return "negation";
    }
    else {
        return NULL;
    }
}


// Подготовка jvm-метода для арифметической операции
void prepareArithmeticConstants(ConstantsTable* table, ExprNode* expr, const char* name) {
    int isPrefix = expr->type == IncPrefixType || expr->type == DecPrefixType;
    int isPostfix = expr->type == IncPostfixType || expr->type == DecPostfixType;
    int isUnaryMinus = expr->type == UminusType;

    ExprNode* receiver = isPrefix || isUnaryMinus ? expr->right : expr->left;

    if (isPrefix || isPostfix) {
        prepareDefaultConstants(table, expr, "dart_objects/DartInt", "(J)V");
        expr->valueConstNum = add_CT(table, int64(1));

        // if (receiver->type == AccessArrElementType) {
        //     expr->setMethodConstNum = addMref_CT(table, "dart_objects/DartList", "set", "(Ldart_objects/DartInt;Ldart_objects/DartObject;)V");
        // }
    }

    int isCompoundAssignment = expr->type == AddAssignType || expr->type == SubAssignType || expr->type == MulAssignType || expr->type == DivAssignType || expr->type == IntDivAssignType || expr->type == ModAssignType;
    
    if ((isPrefix || isPostfix || isCompoundAssignment) && receiver->type == AccessArrElementType) {
        expr->setMethodConstNum = addMref_CT(table, "dart_objects/DartList", "set", "(Ldart_objects/DartInt;Ldart_objects/DartObject;)V");
    }

    if (receiver->semanticType->type == SemanticTypeString) {
        int isMul = expr->type == MulType || expr->type == MulAssignType;

        const char* opName = isMul ? "mulNewString" : "addNewString";
        const char* descriptor = isMul ? "(Ldart_objects/DartInt;)Ldart_objects/DartString;" : "(Ldart_objects/DartString;)Ldart_objects/DartString;";

        expr->methodConstNum = addMref_CT(table, "dart_objects/DartString", opName, descriptor);

        return;
    }

    if (receiver->semanticType->type == SemanticTypeArray) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartList", "addNewList", "(Ldart_objects/DartList;)Ldart_objects/DartList;");

        return;
    }

    const char* descriptor = isUnaryMinus ? "()Ldart_objects/DartNum;" : "(Ldart_objects/DartNum;)Ldart_objects/DartNum;";

    expr->methodConstNum = addMref_CT(table, "dart_objects/DartNum", name, descriptor);

    SemanticType* result = expr->semanticType;
    if (result->type == SemanticTypeInt || result->type == SemanticTypeDouble) {
        expr->castConstNum = addClass_CT(table, result->semanticClass->classJvmName);
    }
}


// Подготовка константы класса внутреннего элемента и глубины списка
void prepareListTypeConstants(ConstantsTable* table, ExprNode* expr, SemanticType* listType) {
    SemanticType* elementType = listType->arrayElementType;
    int32_t depth = 0;

    while (elementType->type == SemanticTypeArray) {
        elementType = elementType->arrayElementType;
        depth++;
    }

    expr->castConstNum = elementType->type == SemanticTypeNull ? 0 : addClass_CT(table, elementType->semanticClass->classJvmName);

    expr->valueConstNum = add_CT(table, int32(depth));
}


// Подготовка констант для операций is, is!, as
void prepareTypeOperatorConstants(ConstantsTable* table, ExprNode* expr) {
    SemanticType* targetType = expr->typeNode->semanticType;

    if (targetType->type == SemanticTypeArray) {
        prepareListTypeConstants(table, expr, targetType);

        if (expr->type == AsType) {
            expr->methodConstNum = addMref_CT(table, "dart_objects/DartList", "castToTypedList", "(Ldart_objects/DartObject;Ljava/lang/Class;I)Ldart_objects/DartList;");
        }
        else {
            const char* method = expr->type == IsType ? "isTypedList" : "isNotTypedList";

            expr->methodConstNum = addMref_CT(table, "dart_objects/DartList", method, "(Ldart_objects/DartObject;Ljava/lang/Class;I)Ldart_objects/DartBool;");
        }

        return;
    }

    const char* targetClass = targetType->semanticClass->classJvmName;

    if (expr->type == AsType) {
        if (targetType->type == SemanticTypeNull) {
            expr->methodConstNum = addMref_CT(table, "dart_objects/DartObject", "castToNull", "(Ldart_objects/DartObject;)Ldart_objects/DartObject;");
        }
        else {
            expr->castConstNum = addClass_CT(table, targetClass);
        }

        return;
    }

    prepareDefaultConstants(table, expr, "dart_objects/DartBool", "(Z)V");

    if (targetType->type != SemanticTypeNull && strcmp(targetClass, "dart_objects/DartObject") != 0) {
        expr->castConstNum = addClass_CT(table, targetClass);
    }

    if (expr->type == NIsType) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartBool", "not", "()Ldart_objects/DartBool;");
    }
}


// Подготовка ссылки на jvm-метод и класс для приведения типа результата (если надо)
void prepareInvocationConstants(ConstantsTable* table, ExprNode* expr, SemanticFunc* target, const char* descriptor) {
    expr->methodConstNum = addMref_CT(table, target->jvmOwnerName, target->jvmName, descriptor);

    SemanticType* result = expr->semanticType;
    if (result->type == SemanticTypeVoid || result->type == SemanticTypeNull) {
        return;
    }

    const char* returnDescriptor = strchr(descriptor, ')') + 1;
    const char* resultClass = result->semanticClass->classJvmName;

    size_t length = strlen(resultClass);

    if (returnDescriptor[0] == 'L' && (strncmp(returnDescriptor + 1, resultClass, length) != 0 || returnDescriptor[length + 1] != ';')) {
        expr->castConstNum = addClass_CT(table, resultClass);
    }
}


// Подготовка констант ноды выражения
void prepareExprNodeConstants(ConstantsTable* table, ExprNode* expr) {
    const char* arithmeticName = getJvmArithmeticName(expr->type);

    if (arithmeticName != NULL) {
        prepareArithmeticConstants(table, expr, arithmeticName);
        return;
    }

    if (expr->type == IntType || expr->type == DoubleType) {
        SemanticType* type = expr->semanticType;
        const char* className = type->semanticClass->classJvmName;

        if (type->type == SemanticTypeDouble) {
            double value = expr->type == IntType ? (double)expr->intValue : expr->doubleValue;

            prepareDefaultConstants(table, expr, className, "(D)V");
            expr->valueConstNum = add_CT(table, double64(value));
        }
        else {
            prepareDefaultConstants(table, expr, className, "(J)V");
            expr->valueConstNum = add_CT(table, int64(expr->intValue));
        }
    }
    else if (expr->type == StringType) {
        prepareDefaultConstants(table, expr, "dart_objects/DartString", "(Ljava/lang/String;)V");

        expr->valueConstNum = addStr_CT(table, expr->strValue);
    }
    else if (expr->type == BoolType) {
        prepareDefaultConstants(table, expr, "dart_objects/DartBool", "(Z)V");
    }
    else if (expr->type == ListLiteralType) {
        prepareDefaultConstants(table, expr, "dart_objects/DartList", "(Ljava/lang/Class;I)V");

        prepareListTypeConstants(table, expr, expr->semanticType);

        expr->methodConstNum = addMref_CT(table, "dart_objects/DartList", "add", "(Ldart_objects/DartObject;)V");
    }
    else if (expr->type == AccessArrElementType) {
        expr->castConstNum = 0;

        if (expr->left->semanticType->type == SemanticTypeString) {
            expr->methodConstNum = addMref_CT(table, "dart_objects/DartString", "get", "(Ldart_objects/DartInt;)Ldart_objects/DartString;");
        }
        else {
            expr->methodConstNum = addMref_CT(table, "dart_objects/DartList", "get", "(Ldart_objects/DartInt;)Ldart_objects/DartObject;");

            if (expr->semanticType->type != SemanticTypeNull) {
                expr->castConstNum = addClass_CT(table, expr->semanticType->semanticClass->classJvmName);
            }
        }
    }
    else if ((expr->type == IdType || expr->type == AccessFieldType) && expr->semanticVar != NULL && expr->semanticVar->isStatic) {
        SemanticVar* field = expr->semanticVar;

        expr->fieldRefConstNum = addFref_CT(table, field->jvmOwnerName, field->varDecl->id, field->jvmDescriptor);

        if (strcmp(field->jvmDescriptor, "D") == 0) {
            prepareDefaultConstants(table, expr, field->type->semanticClass->classJvmName, "(D)V");
        }
    }
    else if (expr->type == IdType || expr->type == AccessFieldType) {
        SemanticFunc* getter = expr->semanticAccessor;

        if (getter == NULL && expr->semanticVar != NULL) {
            getter = expr->semanticVar->defaultGetter;
        }

        if (getter != NULL && getter->type == SemanticGetter) {
            prepareInvocationConstants(table, expr, getter, getter->jvmDescriptor);
        }
    }
    else if ((expr->type == FuncType || expr->type == MethodType || expr->type == NewClassType) && expr->semanticCall != NULL) {
        SemanticCall* call = expr->semanticCall;
        SemanticFunc* target = call->target;
        const char* descriptor = getCallJvmDescriptor(call);

        if (target->type == SemanticConstructor) {
            prepareDefaultConstants(table, expr, target->jvmOwnerName, descriptor);
        }
        else if (target->type == SemanticFunction || target->type == SemanticMethod) {
            prepareInvocationConstants(table, expr, target, descriptor);
        }
    }
    else if (expr->type == EqType && (expr->left->type == IdType || expr->left->type == AccessFieldType)) {
        ExprNode* target = expr->left;
        SemanticFunc* setter = target->semanticAccessor;

        if (setter == NULL && target->semanticVar != NULL) {
            setter = target->semanticVar->defaultSetter;
        }

        if (setter != NULL && setter->type == SemanticSetter) {
            expr->methodConstNum = addMref_CT(table, setter->jvmOwnerName, setter->jvmName, setter->jvmDescriptor);
        }
    }
    else if (expr->type == EqType && expr->left->type == AccessArrElementType) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartList", "set", "(Ldart_objects/DartInt;Ldart_objects/DartObject;)V");
    }
    else if (expr->type == IsType || expr->type == NIsType || expr->type == AsType) {
        prepareTypeOperatorConstants(table, expr);
    }
    else if (expr->type == TernaryOperatorType) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartBool", "getValue", "()Z");
    }
    else if (expr->type == LessType) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartNum", "less", "(Ldart_objects/DartNum;)Ldart_objects/DartBool;");
    }
    else if (expr->type == LEqType) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartNum", "lessOrEqual", "(Ldart_objects/DartNum;)Ldart_objects/DartBool;");
    }
    else if (expr->type == GreaterType) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartNum", "great", "(Ldart_objects/DartNum;)Ldart_objects/DartBool;");
    }
    else if (expr->type == GEqType) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartNum", "greatOrEqual", "(Ldart_objects/DartNum;)Ldart_objects/DartBool;");
    }
    else if (expr->type == EqEqType || expr->type == NEqType) {
        const char* opName = expr->type == EqEqType ? "equalValue" : "notEqualValue";

        expr->methodConstNum = addMref_CT(table, "dart_objects/DartObject", opName, "(Ldart_objects/DartObject;Ldart_objects/DartObject;)Ldart_objects/DartBool;");
    }
    else if (expr->type == NotType) {
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartBool", "not", "()Ldart_objects/DartBool;");
    }
    else if (expr->type == LogAndType || expr->type == LogOrType) {
        prepareDefaultConstants(table, expr, "dart_objects/DartBool", "(Z)V");
        expr->methodConstNum = addMref_CT(table, "dart_objects/DartBool", "getValue", "()Z");
    }
}


// Подготовка констант выражений
void prepareExprConstants(ConstantsTable* table, ExprNode* expr) {
    while (expr != NULL) {
        prepareExprConstants(table, expr->left);
        prepareExprConstants(table, expr->center);
        prepareExprConstants(table, expr->right);

        for (ArgNode* arg = expr->args; arg != NULL; arg = arg->next) {
            prepareExprConstants(table, arg->value);
        }

        prepareExprNodeConstants(table, expr);

        expr = expr->next;
    }
}


// Подготовка констант в stmt
void prepareStmtConstants(ConstantsTable* table, StmtNode* stmt) {
    while (stmt != NULL) {
        prepareExprConstants(table, stmt->exprNode);
        prepareExprConstants(table, stmt->forUpd);

        if (stmt->exprNode != NULL && (stmt->type == IfType || stmt->type == WhileType || stmt->type == DoWhileType || stmt->type == ForType)) {
            stmt->conditionMethodConstNum = addMref_CT(table, "dart_objects/DartBool", "getValue", "()Z");
        }

        if (stmt->varDeclNode != NULL) {
            for (VarDeclaratorNode* var = stmt->varDeclNode->declarators; var != NULL; var = var->next) {
                prepareExprConstants(table, var->init);
            }
        }

        prepareStmtConstants(table, stmt->forInit);
        prepareStmtConstants(table, stmt->trueBranch);
        prepareStmtConstants(table, stmt->falseBranch);
        prepareStmtConstants(table, stmt->body);

        stmt = stmt->next;
    }
}


// Подготовка констант expr у полей, методов и конструкторов
void prepareClassExprConstants(SemanticClass* owner) {
    ConstantsTable* table = owner->constantsTable;
    
    for (size_t i = 0; i < mapSize(&owner->fields); i++) {
        SemanticVar* field = mapValueAt(&owner->fields , i);

        prepareExprConstants(table, field->varDecl->init);
    }

    for (size_t i = 0; i < arrlenu(owner->jvmMethods); i++) {
        SemanticFunc* func = owner->jvmMethods[i];

        for (size_t j = 0; j < mapSize(&func->parameters); j++) {
            SemanticParam* param = mapValueAt(&func->parameters, j);
            
            prepareExprConstants(table, param->paramNode->defaultValue);
        }

        if (func->constructor != NULL) {
            SuperConstructorNode* parent = func->constructor->superConstructor;

            if (parent != NULL) {
                for (ArgNode* arg = parent->arguments; arg != NULL; arg = arg->next) {
                    prepareExprConstants(table, arg->value);
                }
            }

            prepareStmtConstants(table, func->constructor->body);
        }
        else if (func->func != NULL) {
            prepareStmtConstants(table, func->func->body);
        }
    }
}


// Подготовка таблицы констант класса
int prepareClassConstants(SemanticProgram* semantic, SemanticClass* owner) {
    ConstantsTable* table = calloc(1, sizeof(ConstantsTable));

    owner->constantsTable = table;
    owner->thisClassConstNum = addClass_CT(table, owner->classJvmName);

    if (owner->parent != NULL) {
        owner->parentClassConstNum = addClass_CT(table, owner->parent->classJvmName);
    }

    owner->codeNameConstNum = addUtf8_CT(table, "Code");

    for (size_t i = 0; i < mapSize(&owner->fields); i++) {
        SemanticVar* field = mapValueAt(&owner->fields, i);

        field->nameConstNum = addUtf8_CT(table, field->varDecl->id);
        field->descriptorConstNum = addUtf8_CT(table, field->jvmDescriptor);

        field->fieldRefConstNum = addFref_CT(table, field->jvmOwnerName, field->varDecl->id, field->jvmDescriptor);
    }

    for (size_t i = 0; i < arrlenu(owner->jvmMethods); i++) {
        SemanticFunc* func = owner->jvmMethods[i];

        if (!prepareMethodConstants(semantic, table, func)) {
            return 0;
        }
    }

    prepareClassExprConstants(owner);
    return 1;
}




// ----область видимости----
void enterScope(SemanticContext* context, LocalScope* scope) {
    scope->parent = context->scope;
    context->scope = scope;
}


void leaveScope(SemanticContext* context) {
    LocalScope* scope = context->scope;
    context->scope = scope->parent;

    if (context->currentFunc != NULL)
        mapFree(&scope->locals);
    else
        freeMapValues(&scope->locals);
}


int checkLocalDeclared(LocalDeclaration* local, char* id) {
    if (local != NULL && !local->isDeclared) {
        fprintf(stderr, "Local variable '%s' can't be referenced before it is declared.", id);

        return 0;
    }

    return 1;
}



LocalDeclaration* findLocal(SemanticContext* context, char* id) {
    for (LocalScope* scope = context->scope; scope != NULL; scope = scope->parent) {
        LocalDeclaration* decl = mapGet(&scope->locals, id);

        if (decl != NULL)
            return decl;
    }

    return NULL;
}

LocalDeclaration* registerLocal(SemanticContext* context, char* id, SemanticType* type, VarDeclModifier modifier) {
    Map* locals = &context->scope->locals;

    if (mapGet(locals, id) != NULL) {
        duplicateDefinition(id);
        return NULL;
    }

    LocalDeclaration* decl = calloc(1, sizeof(*decl));
    decl->name = id;
    decl->modifer = modifier;
    decl->type = type;

    if (!mapInsert(locals, id, decl)) {
        free(decl);
        return NULL;
    }

    if (context->currentFunc != NULL)
        arrput(context->currentFunc->locals, decl);

    return decl;
}


int declareLocal(SemanticContext* context, char* id, SemanticType* type, VarDeclModifier modifier) {
    LocalDeclaration* decl = registerLocal(context, id, type, modifier);

    if (decl == NULL)
        return 0;

    decl->isDeclared = 1;

    return 1;
}


int predictLocalVars(SemanticContext* context, VarDeclNode* decl) {
    for (VarDeclaratorNode* var = decl->declarators; var != NULL; var = var->next) {
        LocalDeclaration* local = mapGet(&context->scope->locals, var->id);

        if (local != NULL && local->declarator == var)
            continue;

        local = registerLocal(context, var->id, NULL, decl->modifier);

        if (local == NULL)
            return 0;

        local->declarator = var;
        var->local = local;
    }

    return 1;
}


int addParametersToScope(SemanticContext* context, SemanticFunc* func) {
    for (int i = 0; i < mapSize(&func->parameters); i++) {
        SemanticParam* param = mapValueAt(&func->parameters, i);
        char* id = param->paramNode->id;

        if (param->local == NULL) {
            param->local = registerLocal(context, id, param->type, NoModifier);

            if (param->local == NULL)
                return 0;
            
            param->local->isDeclared = 1;
        }

        else if (!mapInsert(&context->scope->locals, id , param->local)) {
            duplicateDefinition(id);

            return 0;
        }
    }

    return 1;
}

// ----область видимости----


// ----анализ stmt----
int prepareForInLocals(SemanticContext* context, ForInVarNode* var, SemanticType* listType) {
    if (context->currentFunc == NULL)
        return 1;

    LocalDeclaration* listLocal = calloc(1, sizeof(LocalDeclaration));
    LocalDeclaration* indexLocal = calloc(1, sizeof(LocalDeclaration));

    listLocal->name = "forInList";
    listLocal->type = listType;
    listLocal->isDeclared = 1;

    indexLocal->name = "forInIndex";
    indexLocal->type = getPrimitiveType(context->semantic, SemanticTypeInt);
    indexLocal->isDeclared = 1;

    arrput(context->currentFunc->locals, listLocal);
    arrput(context->currentFunc->locals, indexLocal);

    var->listLocal = listLocal;
    var->indexLocal = indexLocal;

    return 1;
}


int analizeLocalVarDecl(SemanticContext* context, VarDeclNode* decl) {
    if (!predictLocalVars(context, decl))
        return 0;

    SemanticType* declaredType = NULL;

    if (decl->type != NULL) 
        declaredType = resolveScopedType(context, decl->type, 0);

    int success = 1;

    for (VarDeclaratorNode* var = decl->declarators; var != NULL; var = var->next) {
        LocalDeclaration* local = mapGet(&context->scope->locals, var->id);
        SemanticType* type = declaredType;

        if (decl->type != NULL && declaredType == NULL) {
            if (decl->modifier == ConstModifier)
                local->constCheckState = ConstInvalid;

            local->isDeclared = 1;
            success = 0;
            continue;
        }


        if (var->init == NULL) {
            if (declaredType == NULL || decl->modifier != NoModifier) {
                fprintf(stderr, "The constant '%s' must be initialized.\n", var->id);
                type = NULL;
            }
        }
        else {
            ExprResult value = analyzeValueExpr(context, var->init, declaredType);

            if (value.state != ExprTyped)
                type = NULL;
            else if (declaredType == NULL)
                type = getInferredVariableType(context->semantic, value.type, decl->modifier); 
            else if (checkAssignable(context, value.type, declaredType) != ExprTyped) {
                fputs("A value of type '", stderr);
                printSemanticType(value.type);
                fputs("' can't be assigned to a variable of type '", stderr);
                printSemanticType(declaredType);
                fputs("'\n", stderr);
                fputs("Try changing the type of the variable, or casting the right-hand type to '", stderr);
                printSemanticType(declaredType);
                fputs("'.\n", stderr);
                type = NULL;
            }
        }

        if (decl->modifier == ConstModifier) {
            if (type != NULL && checkConstExpr(context, var->init, 1))
                local->constCheckState = ConstValid;
            else {
                local->constCheckState = ConstInvalid;
                type = NULL;
            }
        }

        local->type = type;
        local->isDeclared = 1;

        if (type == NULL)
            success = 0;
    }

    return success;
}

int analizeReturn(SemanticContext* context, ExprNode* expr) {
    SemanticFunc* func = context->currentFunc;
    SemanticType* returnType = func->returnType;
    int isReturnVoid = returnType->type == SemanticTypeVoid;

    if (func->type == SemanticConstructor) {
        if (expr == NULL)
            return 1;

        fputs("Constructors can't return values.\n", stderr);
        return 0;
    }

    if (expr == NULL) {
        if (isReturnVoid || returnType->type == SemanticTypeNull)
            return 1;

        fputs("The return value is missing after 'return'.", stderr);
        return 0;
    }
    
    ExprResult value = isReturnVoid ? analyzeExpr(context, expr, returnType) : analyzeValueExpr(context, expr, returnType);

    if (value.state != ExprTyped) 
        return 0;

    if (checkAssignable(context, value.type, returnType) == ExprTyped || (isReturnVoid && (value.type->type == SemanticTypeVoid || value.type->type == SemanticTypeNull)))
        return 1;

    fputs("A value of type '", stderr);
    printSemanticType(value.type);
    fprintf(stderr, "' can't be returned from the function '%s' because it has a return type of '", context->currentFunc->name);
    printSemanticType(returnType);
    fputs("'.\n", stderr);
    return 0;
}


int analyzeCondition(SemanticContext* context, ExprNode* expr) {
    SemanticType* boolType = getPrimitiveType(context->semantic, SemanticTypeBool);
    ExprResult result = analyzeValueExpr(context, expr, boolType);

    if (result.state != ExprTyped)
        return 0;

    if (result.type->type != SemanticTypeBool) {
        fputs("Conditions must have a static type of 'bool'.", stderr);
        return 0;
    }

    return 1;
}


int analyzeSubstatement(SemanticContext* context, StmtNode* stmt) {
    if (stmt->type == BlockType)
        return analizeStmt(context, stmt);

    LocalScope scope = {0};
    enterScope(context, &scope);

    int success = analizeStmt(context, stmt);
    leaveScope(context);

    return success;
}


int analyzeLoopBody(SemanticContext* context, StmtNode* body) {
    context->cycleDead++;
    int success = analyzeSubstatement(context, body);
    context->cycleDead--;

    return success;
}


int analyzeForIn(SemanticContext* context, StmtNode* stmt) {
    ForInVarNode* var = stmt->forInVar;
    var->local = NULL;
    var->semanticVar = NULL;
    var->semanticAccessor = NULL;
    var->listLocal = NULL;
    var->indexLocal = NULL;

    int existing = var->varType == ExistingVarType;
    SemanticType* targetType = NULL;

    if (existing) {
        ExprNode target = {0};
        target.type = IdType;
        target.id = var->id;

        ExprResult result = analyzeAssignableTarget(context, &target, MemberWrite);

        if (result.state != ExprTyped)
            return 0;

        targetType = result.type;

        var->local = target.local;
        var->semanticVar = target.semanticVar;
        var->semanticAccessor = target.semanticAccessor;
    }
    else if (var->type != NULL) {
        targetType = resolveScopedType(context, var->type, 0);

        if (targetType == NULL)
            return 0;
    }

    SemanticType* expectedList = targetType != NULL ? getListType(context, targetType) : NULL;
    ExprResult source = analyzeValueExpr(context, stmt->exprNode, expectedList);

    if (source.state != ExprTyped)
        return 0;

    SemanticType* elementType = getListElementType(source.type);

    if (elementType == NULL) {
        fputs("The type '", stderr);
        printSemanticType(source.type);
        fputs("' used in the 'for' loop must implement 'Iterable'.\n", stderr);
        
        return 0;
    }

    if (targetType != NULL && checkAssignable(context, elementType, targetType) != ExprTyped) {
        fputs("The element type '", stderr);
        printSemanticType(elementType);
        fputs("' can't be assigned to the list type '", stderr);
        printSemanticType(targetType);
        fputs("'.\n", stderr);

        return 0;
    }

    if (!prepareForInLocals(context, var, source.type))
        return 0;

    if (existing)
        return analyzeLoopBody(context, stmt->body);

    LocalScope scope = {0};
    enterScope(context, &scope);

    SemanticType* variableType = targetType != NULL ? targetType : elementType;
    int success = declareLocal(context, var->id, variableType, var->modifier);

    if (success) {
        LocalDeclaration* local = findLocal(context, var->id);
        local->forInVar = var;
        var->local = local;

        success = analyzeLoopBody(context, stmt->body);
    }

    leaveScope(context);

    return success;
}


int analizeStmt(SemanticContext* context, StmtNode* stmt) {
    switch (stmt->type) {
    case VarDeclType: 
        return analizeLocalVarDecl(context, stmt->varDeclNode);

    case ExprType: 
        return analyzeExpr(context, stmt->exprNode, NULL).state == ExprTyped;

    case EmptyType:
        return 1;

    case ForType: {
        LocalScope scope = {0};
        enterScope(context, &scope);
        int success = 1;

        if (stmt->forInit != NULL && !analizeStmt(context, stmt->forInit))
            success = 0;

        if (stmt->exprNode != NULL && !analyzeCondition(context, stmt->exprNode))
            success = 0;

        for (ExprNode* forUpd = stmt->forUpd; forUpd != NULL; forUpd = forUpd->next) {
            ExprResult result = analyzeExpr(context, forUpd, NULL);

            if (result.state != ExprTyped)
                success = 0;
        }

        if (!analyzeLoopBody(context, stmt->body))
            success = 0;

        leaveScope(context);
        return success;
    }

    case ForInType:
        return analyzeForIn(context, stmt);

    case WhileType: {
        int conditionOk = analyzeCondition(context, stmt->exprNode);
        int bodyOk = analyzeLoopBody(context, stmt->body);

        return conditionOk && bodyOk;
    }

    case DoWhileType: {
        int conditionOk = analyzeLoopBody(context, stmt->body);
        int bodyOk = analyzeCondition(context, stmt->exprNode);

        return conditionOk && bodyOk;
    }

    case IfType: {
        int conditionOk = analyzeCondition(context, stmt->exprNode);
        int isTrue = analyzeSubstatement(context, stmt->trueBranch);
        int isFalse = 1;

        if (stmt->falseBranch != NULL)
            isFalse = analyzeSubstatement(context, stmt->falseBranch);

        return conditionOk && isFalse && isTrue;
    }

    
    case ReturnType: 
        return analizeReturn(context, stmt->exprNode);

    case BlockType: {
        LocalScope scope = {0};
        enterScope(context, &scope);

        for (StmtNode* child = stmt->body; child != NULL; child = child->next) {
            if (child->type == VarDeclType && !predictLocalVars(context, child->varDeclNode)) {
                leaveScope(context);
                return 0;
            }
        }

        int success = 1;
        for (StmtNode* child = stmt->body; child != NULL; child = child->next) {
            if (!analizeStmt(context, child))
                success = 0;
        }

        leaveScope(context);
        return success;
    }

    case BreakType:
    case ContinueType: {
        if (context->cycleDead != 0)
            return 1;
        
        char* keyword = stmt->type == BreakType ? "break" : "continue";
        fprintf(stderr, "A %s statement can't be used outside of a loop or switch statement.\nTry removing the %s statement.\n", keyword, keyword);
        
        return 0;
    }
    
    default:
        return 0;
    }
}


int assignLocalSlots(SemanticFunc* func) {
    int firstSlot = func->isStatic ? 0 : 1;

    int paramCount = mapSize(&func->parameters);
    int localCount = arrlen(func->locals);

    int flagsSlot = firstSlot + paramCount;

    for (int i = 0; i < paramCount; i++) {
        SemanticParam* param = mapValueAt(&func->parameters, i);

        if (param->local != func->locals[i]) {
            return 0;
        }

        param->local->jvmSlot = (uint16_t)(firstSlot + i);

        param->jvmPresenceSlot = isOptionalParameter(param) ? flagsSlot++ : -1;
    }

    int slot = flagsSlot + func->jvmConstructorMarkers;

    for (int i = paramCount; i < localCount; i++) {
        func->locals[i]->jvmSlot = (uint16_t)slot++;
    }

    func->maxLocals = (uint16_t)slot;

    return 1;
}


int analyzeFuncBody(SemanticProgram* semantic, SemanticFunc* func) {
    if (func == NULL)
        return 1;

    if (!func->signatureValid)
        return 0;

    StmtNode* body;

    if (func->type == SemanticConstructor)
        body = func->constructor->body;
    else 
        body = func->func->body;

    SemanticContext context = {0};
    context.semantic = semantic;
    context.currentClass = func->owner;
    context.currentFunc = func;

    LocalScope paramererScope = {0};
    enterScope(&context, &paramererScope);

    int success = addParametersToScope(&context, func);

    if (success && body != NULL)
        success = analizeStmt(&context, body);

    leaveScope(&context);

    return success;
}


int analyzeFuncBodies(SemanticProgram* semantic, Map* funcs) {
    int success = 1;

    for (int i = 0; i < mapSize(funcs); i++) {
        SemanticFunc* func = mapValueAt(funcs, i);

        success = analyzeFuncBody(semantic, func) && success;
    }

    return success;
}

// ----анализ stmt----


/*
НЕСМЕШНЫЕ ПРИКОЛЫ:

1. Че с глобальными переменными йоу?
int x = 10;

class A {
  int x = 10;
}
------------------------------------------


*/

// ЭТАПЫ

int octavia_stage1(SemanticProgram* semantic) {
    if (!registerBaseClass(semantic) || !registerBaseMembers(semantic))
        return 0;

    int success = 1;

    for (TopLevelDeclNode* node = semantic->program->topLevelDeclNode; 
        node != NULL; 
        node = node->next) {
        
        if (node->type == TopLevelFuncDeclType) {
            FuncDeclNode* funcDecl = node->funcDeclNode;
            
            SemanticFunc* semanticFunc = calloc(1, sizeof(SemanticFunc));

            semanticFunc->name = funcDecl->id;
            semanticFunc->type = SemanticFunction;
            semanticFunc->isStatic = 1;
            semanticFunc->func = funcDecl;

            if(topLevelNameTaken(semantic, funcDecl->id) || !mapInsert(&semantic->functions, funcDecl->id, semanticFunc)) {
                duplicateDefinition(funcDecl->id);
                free(semanticFunc);
                success = 0;
            }

        }
        else if (node->type == TopLevelVarDeclType) {
            VarDeclNode* varDecl = node->varDeclNode;

            for (VarDeclaratorNode* varDeclarator = varDecl->declarators; varDeclarator != NULL; varDeclarator = varDeclarator->next) {
                SemanticVar* semanticVar = calloc(1, sizeof(SemanticVar));

                semanticVar->varDecl = varDeclarator;
                semanticVar->declType = varDecl->type;
                semanticVar->modifier = varDecl->modifier;

                if (topLevelNameTaken(semantic, varDeclarator->id) || !mapInsert(&semantic->globalVars, varDeclarator->id, semanticVar)) {
                    duplicateDefinition(varDeclarator->id);
                    free(semanticVar);
                    success = 0;
                }
            }
        }
        else if (node->type == TopLevelClassDeclType) {
            if (!registerClass(semantic, node->classDeclNode)) {
                success = 0;
            }        
        }
    }


    return success;
}


int octavia_stage2(SemanticProgram* semantic) {
    if (!resolveClassExtends(semantic)) {
        return 0; //пока тут оставлю выход, а то все сломается и умрет, потом исправить не забыть
    }    
    
    int success = resolveFuncSignaturesInMap(semantic, &semantic->functions);
    success = resolveClassMemberTypes(semantic) && success;
    success = resolveGlobalVarTypes(semantic) && success;
    success = checkExtendsMemberConflicts(semantic) && success;
    success = checkMethodOverrides(semantic) && success;
    success = checkAbstractMethods(semantic) && success;
    success = registerDefaultConstructors(semantic) && success;
    success = checkSuperConstructors(semantic) && success;

    SemanticContext* context = calloc(1, sizeof(SemanticContext));
    context->semantic = semantic;

    success = checkFieldInitializers(context) && success;

    for (size_t i = 0; i < mapSize(&semantic->globalVars); i++) {
        SemanticVar* semanticVar = mapValueAt(&semantic->globalVars, i);

        if (!checkVariableInitializer(context, semanticVar)) {
            success = 0;
        }
    }

    success = checkClassProperties(semantic) && success;
    success = checkConstDeclarations(semantic) && success;
    success = checkAllParameterDefaults(semantic) && success;

    return success;
}


int octavia_stage3(SemanticProgram* semantic) {
    int success = analyzeFuncBodies(semantic, &semantic->functions);

    for (int i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* class = mapValueAt(&semantic->classes, i);

        success = analyzeFuncBodies(semantic, &class->methods) && success;
        success = analyzeFuncBodies(semantic, &class->getters) && success;
        success = analyzeFuncBodies(semantic, &class->setters) && success;
        success = analyzeFuncBodies(semantic, &class->namedConstructors) && success;
        success = analyzeFuncBody(semantic, class->unnamedConstructor) && success;
    }

    return success;
}


int octavia_stage4(SemanticProgram* semantic) {
    if (semantic->mainClass != NULL) {
        return 1;
    }

    SemanticFunc* mainFunc = findMainFunction(semantic);

    if (mainFunc == 0) {
        return 0;
    }

    SemanticClass* mainClass = calloc(1, sizeof(SemanticClass));

    if (mainClass == NULL) {
        return 0;
    }

    mainClass->className = "Main";
    mainClass->classJvmName = "^Main";
    mainClass->instanceType = SemanticTypeClass;
    mainClass->parent = mapGet(&semantic->baseClasses, "Object");

    for (size_t i = 0; i < mapSize(&semantic->globalVars); i++) {
        SemanticVar* var = mapValueAt(&semantic->globalVars, i);

        if (!mapInsert(&mainClass->fields, var->varDecl->id, var)) {
            return 0;
        }

        var->isStatic = 1;
    }

    for (size_t i = 0; i < mapSize(&semantic->functions); i++) {
        SemanticFunc* func = mapValueAt(&semantic->functions, i);

        if (!mapInsert(&mainClass->methods, func->name, func)) {
            return 0;
        }

        func->isStatic = 1;
    }

    if (!prepareBaseFunctions(semantic)) {
        return 0;
    }

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);

        if (!prepareClassFields(semanticClass) || !prepareClassFunctions(semanticClass) || !prepareClassJvmMethods(semantic, semanticClass)) {
            return 0;
        }
    }

    if (!prepareClassFields(mainClass) || !prepareClassFunctions(mainClass) || !prepareClassJvmMethods(semantic, mainClass) || !prepareEntryPoint(mainClass, mainFunc)) {
        return 0;
    }

    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);

        if (!prepareClassConstants(semantic, semanticClass)) {
            return 0;
        }
    }

    if (!prepareClassConstants(semantic, mainClass)) {
        return 0;
    }

    semantic->mainClass = mainClass;
    semantic->mainFunc = mainFunc;

    return 1;
}





void freeMapValues(Map* map) {
    for (size_t i = 0; i < mapSize(map); i++) {
        free(mapValueAt(map, i));
    }

    mapFree(map);
}

void freeSemanticFunc(SemanticFunc* func) {
    if (func == NULL)
        return;

    for (int i = 0; i < arrlen(func->locals); i++)
        free(func->locals[i]);

    arrfree(func->locals);
    free(func);
}

void freeFunMap(Map* funcs) {
    for (int i = 0; i < mapSize(funcs); i ++)
        freeSemanticFunc(mapValueAt(funcs, i));

    mapFree(funcs);
}


void octavia_stock(SemanticProgram* semantic) { //semantic_free
    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);
        freeMapValues(&semanticClass->fields);
        freeFunMap(&semanticClass->methods);
        freeFunMap(&semanticClass->getters);
        freeFunMap(&semanticClass->setters);
        freeFunMap(&semanticClass->namedConstructors);
        freeSemanticFunc(semanticClass->unnamedConstructor);
    }

    freeMapValues(&semantic->classes);
    freeMapValues(&semantic->baseClasses);
    freeFunMap(&semantic->functions);
    freeMapValues(&semantic->globalVars);
}



// ---- Реализация функций для ConstantsTable ----

uint16_t add_CT(ConstantsTable* table, JvmConstant constant) {
    uint16_t i = 0;
    for (;i < arrlen(table->values); i++) {
        if (equalsJC(table->values[i], constant))
            break;
    }

    if (i == arrlen(table->values)) {
        int slots = (constant.type == LONG || constant.type == DOUBLE) ? 2 : 1;

        arrput(table->values, constant);
        
        if (slots == 2)
            arrput(table->values, ((JvmConstant){0}));
    }
    else if (constant.type == UTF8)
        free(constant.utf8Value);
    
    return i+1;
}

uint16_t addUtf8_CT(ConstantsTable* table, const char* str) {
    return add_CT(table, utf8(str));
}

uint16_t addClass_CT(ConstantsTable* table, const char* className) {
    uint16_t classConstNum = add_CT(table, utf8(className));
    return add_CT(table, classConst(classConstNum));
}

uint16_t addStr_CT(ConstantsTable* table, const char* strConstant) {
    uint16_t strConstNum = add_CT(table, utf8(strConstant));
    return add_CT(table, str(strConstNum));
}

uint16_t addNt_CT(ConstantsTable* table, const char* name, const char* descriptor) {
    uint16_t nameConstNum = addUtf8_CT(table, name);
    uint16_t descriptorConstNum = addUtf8_CT(table, descriptor);
    return add_CT(table, nt(nameConstNum, descriptorConstNum));
}

uint16_t addFref_CT(ConstantsTable* table, const char* className, const char* name, const char* descriptor) {
    uint16_t classConstNum = addClass_CT(table, className);
    uint16_t ntConstNum = addNt_CT(table, name, descriptor);
    return add_CT(table, fref(classConstNum, ntConstNum));
}

uint16_t addMref_CT(ConstantsTable* table, const char* className, const char* name, const char* descriptor) {
    uint16_t classConstNum = addClass_CT(table, className);
    uint16_t ntConstNum = addNt_CT(table, name, descriptor);
    return add_CT(table, mref(classConstNum, ntConstNum));
}


// ---- Реализация функций для JvmConstant ----

JvmConstant utf8(const char* str) {
    JvmConstant result = {0};
    result.type = UTF8;
    result.utf8Value = strdup(str);

    return result;
}

JvmConstant int32(int32_t value) {
    JvmConstant result = {0};
    result.type = INT;
    result.boolValue = value;

    return result;
}

JvmConstant int64(int64_t value) {
    JvmConstant result = {0};
    result.type = LONG;
    result.longValue = value;

    return result;
}

JvmConstant double64(double value) {
    JvmConstant result = {0};
    result.type = DOUBLE;
    result.doubleValue = value;

    return result;
}

JvmConstant str(uint16_t strConstNum) {
    JvmConstant result = {0};
    result.type = STR;
    result.constNum1 = strConstNum;

    return result;
}

JvmConstant classConst(uint16_t classNameConstNum) {
    JvmConstant result = {0};
    result.type = CLASS;
    result.constNum1 = classNameConstNum;

    return result;
}

JvmConstant nt(uint16_t nameConstNum, uint16_t descriptorConstNum) {
    JvmConstant result = {0};
    result.type = NT;
    result.constNum1 = nameConstNum;
    result.constNum2 = descriptorConstNum;

    return result;
}

JvmConstant fref(uint16_t classConstNum, uint16_t ntConstNum) {
    JvmConstant result = {0};
    result.type = FREF;
    result.constNum1 = classConstNum;
    result.constNum2 = ntConstNum;
    return result;
}

JvmConstant mref(uint16_t classConstNum, uint16_t ntConstNum) {
    JvmConstant result = {0};
    result.type = MREF;
    result.constNum1 = classConstNum;
    result.constNum2 = ntConstNum;

    return result;
}

int equalsJC(JvmConstant constant1, JvmConstant constant2) {
    return (constant1.type == constant2.type &&
    (constant1.utf8Value == constant2.utf8Value ||
    constant1.utf8Value != NULL && constant2.utf8Value != NULL &&
    strcmp(constant1.utf8Value, constant2.utf8Value) == 0) &&
    constant1.boolValue == constant2.boolValue &&
    constant1.longValue == constant2.longValue &&
    constant1.doubleValue == constant2.doubleValue &&
    constant1.constNum1 == constant2.constNum1 &&
    constant1.constNum2 == constant2.constNum2);
}

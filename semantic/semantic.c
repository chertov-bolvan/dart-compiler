#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "stb_ds.h"
#include "semantic.h"

// ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ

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


SemanticType* resolveType(SemanticProgram* semantic, const TypeNode* typeNode, int inList) {
    
    switch (typeNode->type) {
        case VoidTType:
            return getSemanticType(semantic, SemanticTypeVoid, NULL, NULL);

        case ListTType: {
            SemanticType* innerType = resolveType(semantic, typeNode->innerType, 1);

            if (!innerType) {
                return NULL;
            }

            SemanticClass* arrayClass = mapGet(&semantic->baseClasses, "List");

            return getSemanticType(semantic, SemanticTypeArray, arrayClass, innerType);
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
        return getSemanticType(semantic, semanticClass->instanceType, semanticClass, NULL);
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


int resolveFunctionSignature(SemanticProgram* semantic, SemanticFunc* semanticFunc) {
    const FuncDeclNode* funcDecl = semanticFunc->func;

    semanticFunc->returnType = resolveType(semantic, funcDecl->type, 0);
    int success = (semanticFunc->returnType != NULL) ? 1 : 0;

    for (ParamNode* paramNode = funcDecl->parameters; paramNode != NULL; paramNode = paramNode->next) {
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
                    continue;
                }

                for (VarDeclaratorNode* varDeclarator = varDecl->declarators; varDeclarator != NULL; varDeclarator = varDeclarator->next) {
                    SemanticVar* semanticVar = mapGet(&semantic->globalVars, varDeclarator->id);

                    semanticVar->type = varType;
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


char* declaredTypeToString(TypeNode* type) {
    size_t listDepth = 0;

    while (type != NULL && type->type == ListTType) {
        listDepth++;
        type = type->innerType;
    }

    char* name = "unknown";

    if (type != NULL) {
        if (type->type == VoidTType) {
            name = "void";
        }
        else if (type->type == IdTType && type->id != NULL) {
            name = type->id;
        }
    }

    size_t length = strlen(name);

    if (listDepth > (SIZE_MAX - length - 1) / 6) {
        return NULL;
    }

    char* result = malloc(6 * listDepth + length + 1);
    if (result == NULL) {
        return NULL;
    }

    char* temp = result;
    for (size_t i = 0; i < listDepth; i++) {
        memcpy(temp, "List<", 5);
        temp += 5;
    }

    memcpy(temp, name, length);
    temp += length;

    memset(temp, '>', listDepth);
    temp += listDepth;
    *temp = '\0';

    return result;
}


int isNumericPrimitive(const SemanticType* semanticType) {
    return semanticType->type == SemanticTypeInt || semanticType->type == SemanticTypeDouble;
}


SemanticType* getPrimitiveType(SemanticProgram* semantic, SemanticTypeEnum type) {
    SemanticClass* semanticClass = mapGet(&semantic->baseClasses, getPrimitiveTypeName(type));

    return getSemanticType(semantic, type, semanticClass, NULL);
}


SemanticType* resolvePrimitiveExpr(SemanticProgram* semantic, ExprNode* expr, int expectDouble, int* success) {
    if (expr == NULL) {
        return NULL;
    }

    SemanticTypeEnum expectedIntTo = SemanticTypeInt;
    if (expectDouble) {
        expectedIntTo = SemanticTypeDouble;
    }

    switch (expr->type) {
        case IntType:
            return getPrimitiveType(semantic, expectedIntTo);
        case DoubleType:
            return getPrimitiveType(semantic, SemanticTypeDouble);
        case BoolType:
            return getPrimitiveType(semantic, SemanticTypeBool);
        case StringType:
            return getPrimitiveType(semantic, SemanticTypeString);
        case UminusType: {
            ExprNode* right = expr->right;
            int isDouble = expectDouble && right->type == IntType && !right->insideParens;

            SemanticType* semanticType = resolvePrimitiveExpr(semantic, right, isDouble, success);

            if (semanticType == NULL || isNumericPrimitive(semanticType)) {
                return semanticType;
            }

            fprintf(stderr, "The operator 'unary-' isn't defined for the type '%s'. Try defining the operator 'unary-'.\n", getPrimitiveTypeName(semanticType->type));

            *success = 0;
            return NULL;
        }

        default:
            break;
    }

    const char* operator = getArithmeticOperator(expr->type);
    if (operator == NULL) {
        return NULL;
    }

    SemanticType* left = resolvePrimitiveExpr(semantic, expr->left, 0, success);

    int isRightDouble = expectDouble && left != NULL && left->type == SemanticTypeInt && expr->type != DivType && expr->type != IntDivType;

    SemanticType* right = resolvePrimitiveExpr(semantic, expr->right, isRightDouble, success);

    if (left == NULL || right == NULL) {
        return NULL;
    }

    const char* expectedType = NULL;
    if (left->type == SemanticTypeString && (expr->type == AddType || expr->type == MulType)) {
        SemanticTypeEnum expectedOperandType = expr->type == AddType ? SemanticTypeString : SemanticTypeInt;

        if (right->type == expectedOperandType) {
            return left;
        }
        
        expectedType = getPrimitiveTypeName(expectedOperandType);
    }
    else if (left->type == SemanticTypeInt || left->type == SemanticTypeDouble) {
        if (right->type == SemanticTypeInt || right->type == SemanticTypeDouble) {
            if (expr->type == IntDivType) {
                return getPrimitiveType(semantic, SemanticTypeInt);
            }
            if (expr->type == DivType || left->type == SemanticTypeDouble || right->type == SemanticTypeDouble) {
                return getPrimitiveType(semantic, SemanticTypeDouble);
            }

            return left;
        }

        expectedType = "num";
    }

    if (expectedType != NULL) {
        fprintf(stderr, "The argument type '%s' can't be assigned to the parameter type '%s'.\n", getPrimitiveTypeName(right->type), expectedType);
    }
    else {
        fprintf(stderr, "The operator '%s' isn't defined for the type '%s'. Try defining the operator '%s'.\n", operator, getPrimitiveTypeName(left->type), operator);
    }

    *success = 0;
    return NULL;
}


int checkVariableInitializer(SemanticProgram* semantic, SemanticVar* semanticVar) {
    if (semanticVar->declType != NULL && semanticVar->type == NULL) {
        return 0;
    }

    int success = 1;
    int expectDouble = semanticVar->type != NULL && semanticVar->type->type == SemanticTypeDouble;

    ExprNode* initExpr = semanticVar->varDecl->init;
    SemanticType* initType = resolvePrimitiveExpr(semantic, initExpr, expectDouble, &success);

    if (initType == NULL) {
        return success;
    }

    if (semanticVar->declType == NULL) {
        semanticVar->type = initType;
        return 1;
    }

    for (SemanticClass* semanticClass = initType->semanticClass; semanticClass != NULL; semanticClass = semanticClass->parent) {
        if (semanticClass == semanticVar->type->semanticClass) {
            return 1;
        } 
    }

    char* typeName = declaredTypeToString(semanticVar->declType);
    const char* displayTypeName = typeName != NULL ? typeName : "ERROR";

    fprintf(stderr, "A value of type '%s' can't be assigned to a variable of type '%s'. Try changing the type of the variable, or casting the right-hand type to '%s'.\n", getPrimitiveTypeName(initType->type), displayTypeName, displayTypeName);

    free(typeName);

    return 0;
}


// вспомогательный функции работы с классами dart

int registerBaseClass(SemanticProgram* semantic) {
    struct {
        char* name;
        char* classJvmName;
        char* parentName;
        SemanticTypeEnum type;
    } classes[7] = {
        {"Object", "dart_objects/DartObject", NULL, SemanticTypeClass},
        {"num", "dart_objects/DartNum", "Object", SemanticTypeClass},
        {"int", "dart_objects/DartInt", "num", SemanticTypeInt},
        {"double", "dart_objects/DartDouble", "num", SemanticTypeDouble},
        {"bool", "dart_objects/DartBool", "Object", SemanticTypeBool},
        {"String", "dart_objects/DartString", "Object", SemanticTypeString},
        {"List", "dart_objects/DartList", "Object", SemanticTypeArray},
    };

    for (int i = 0; i < 7; i++) {
        SemanticClass* class = calloc(1, sizeof(SemanticClass));

        if (class == NULL)
            return 0;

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
    if (!registerBaseClass(semantic))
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
    int success = 1;

    for (size_t i = 0; i < mapSize(&semantic->functions); i++) {
        SemanticFunc* semanticFunc = mapValueAt(&semantic->functions, i);

        if (!resolveFunctionSignature(semantic, semanticFunc)) {
            success = 0;
        }
    }

    success = resolveGlobalVarTypes(semantic) && success;

    for (size_t i = 0; i < mapSize(&semantic->globalVars); i++) {
        SemanticVar* semanticVar = mapValueAt(&semantic->globalVars, i);

        if (!checkVariableInitializer(semantic, semanticVar)) {
            success = 0;
        }
    }

    return success;
}


void freeMapValues(Map* map) {
    for (size_t i = 0; i < mapSize(map); i++) {
        free(mapValueAt(map, i));
    }

    mapFree(map);
}


void octavia_stock(SemanticProgram* semantic) { //semantic_free
    for (size_t i = 0; i < mapSize(&semantic->classes); i++) {
        SemanticClass* semanticClass = mapValueAt(&semantic->classes, i);
        freeMapValues(&semanticClass->fields);
        freeMapValues(&semanticClass->methods);
        freeMapValues(&semanticClass->getters);
        freeMapValues(&semanticClass->setters);
        freeMapValues(&semanticClass->namedConstructors);
        free(semanticClass->unnamedConstructor);
    }

    freeMapValues(&semantic->classes);
    freeMapValues(&semantic->baseClasses);
    freeMapValues(&semantic->functions);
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

uint16_t addUtf8_CT(ConstantsTable* table, char* str) {
    return add_CT(table, utf8(str));
}

uint16_t addClass_CT(ConstantsTable* table, char* className) {
    uint16_t classConstNum = add_CT(table, utf8(className));
    return add_CT(table, classConst(classConstNum));
}

uint16_t addStr_CT(ConstantsTable* table, char* strConstant) {
    uint16_t strConstNum = add_CT(table, utf8(strConstant));
    return add_CT(table, str(strConstNum));
}

uint16_t addNt_CT(ConstantsTable* table, char* name, char* descriptor) {
    uint16_t nameConstNum = addUtf8_CT(table, name);
    uint16_t descriptorConstNum = addUtf8_CT(table, descriptor);
    return add_CT(table, nt(nameConstNum, descriptorConstNum));
}

uint16_t addFref_CT(ConstantsTable* table, char* className, char* name, char* descriptor) {
    uint16_t classConstNum = addClass_CT(table, className);
    uint16_t ntConstNum = addNt_CT(table, name, descriptor);
    return add_CT(table, fref(classConstNum, ntConstNum));
}

uint16_t addMref_CT(ConstantsTable* table, char* className, char* name, char* descriptor) {
    uint16_t classConstNum = addClass_CT(table, className);
    uint16_t ntConstNum = addNt_CT(table, name, descriptor);
    return add_CT(table, mref(classConstNum, ntConstNum));
}


// ---- Реализация функций для JvmConstant ----

JvmConstant utf8(char* str) {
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
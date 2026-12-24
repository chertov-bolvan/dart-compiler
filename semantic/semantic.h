#pragma once

// потом нормально заинклюдить
#include "string.h"
#include <stdint.h>
#include "../map/map.h"
#include "../parser/nodes/global/global_nodes.h"


typedef struct JvmConstant JvmConstant;
typedef struct ConstantsTable ConstantsTable;

typedef struct LocalScope LocalScope;
typedef struct LocalDeclaration LocalDeclaration;


typedef enum SemanticFuncType {
    SemanticFunction, SemanticMethod, SemanticGetter, SemanticSetter, SemanticConstructor, SemanticClassInitializer, SemanticMainFunction
} SemanticFuncType;


typedef enum SemanticTypeEnum {
    SemanticTypeInt, SemanticTypeDouble, SemanticTypeBool, SemanticTypeString, SemanticTypeVoid, SemanticTypeClass, SemanticTypeArray, SemanticTypeNull
} SemanticTypeEnum;


typedef enum VarTypeState {
    VarTypeUnknown, VarTypeResolving, VarTypeResolved, VarTypeFailed, VarTypeDeferred
} VarTypeState;


typedef enum ExprState {
    ExprTyped, ExprFailed, ExprDeferred
} ExprState;


typedef enum ConstCheckState {
    ConstUnchecked, ConstChecking, ConstValid, ConstInvalid
} ConstCheckState;


typedef enum ClassMemberAccess {
    MemberRead, MemberWrite, MemberCall, MemberUpdate
} ClassMemberAccess;


typedef enum MemberReceiverType {
    ReceiverInstance, ReceiverClass, ReceiverLocal, ReceiverSuper
} MemberReceiverType;


typedef struct MemberReceiver {
    ExprState state;
    struct SemanticClass* owner;
    MemberReceiverType type;

    struct SemanticType* valueType;
} MemberReceiver;


typedef struct ResolvedMember {
    struct SemanticClass* owner;
    struct SemanticVar* field;
    struct SemanticFunc* function;
} ResolvedMember;


typedef struct MemberSelection  {
    struct ResolvedMember member;
    struct ResolvedMember readMember;
} MemberSelection;


typedef struct ExprResult {
    ExprState state;
    struct SemanticType* type;
} ExprResult;


typedef struct TypeStep {
    struct SemanticVar* var;
    struct TypeStep* prev;
} TypeStep;


typedef struct SemanticContext {
    struct SemanticProgram* semantic;
    struct SemanticClass* currentClass;
    struct SemanticFunc* currentFunc;
    int inSuperInitializer;

    struct LocalScope* scope;

    TypeStep* typeStep;

    uint32_t cycleDead;
} SemanticContext;


typedef struct SemanticType {
    SemanticTypeEnum type;

    struct SemanticClass* semanticClass;
    struct SemanticType* arrayElementType;
    struct SemanticType* next;
} SemanticType;


typedef struct SemanticCall {
    struct SemanticFunc* target;
    struct ArgNode** argsByParam;
    struct SemanticCall* next;
} SemanticCall;


typedef struct SemanticProgram {
    struct ProgramNode* program;

    Map classes;
    Map baseClasses;
    
    Map functions;
    Map globalVars;

    Map baseFunctions;

    struct SemanticType* semanticTypes;

    struct SemanticCall* calls;

    struct SemanticClass* mainClass;
    struct SemanticFunc* mainFunc;
} SemanticProgram;


typedef struct SemanticClass {
    struct ClassDeclNode* classDecl;
    struct SemanticClass* parent;

    Map fields;
    Map methods;
    Map getters;
    Map setters;

    Map namedConstructors;
    struct SemanticFunc* unnamedConstructor;

    uint16_t codeNameConstNum;
    uint16_t thisClassConstNum;
    uint16_t parentClassConstNum;
    ConstantsTable* constantsTable;

    const char* className;

    char* classJvmName;
    SemanticTypeEnum instanceType;

    struct SemanticFunc** jvmMethods;
} SemanticClass;


typedef struct SemanticVar {
    struct VarDeclaratorNode* varDecl;
    struct TypeNode* declType;

    VarDeclModifier modifier;

    struct SemanticClass* owner;
    int isStatic;

    uint16_t nameConstNum;
    uint16_t descriptorConstNum;
    uint16_t fieldRefConstNum;

    struct SemanticType* type;    

    VarTypeState typeState;

    ConstCheckState constCheckState;

    const char* jvmDescriptor;
    const char* jvmOwnerName;

    struct SemanticFunc* defaultGetter;
    struct SemanticFunc* defaultSetter;
} SemanticVar;


typedef struct SemanticParam {
    const ParamNode* paramNode;
    struct SemanticType* type;

    LocalDeclaration* local;

    int isListElement;

    int jvmPresenceSlot;
} SemanticParam;


typedef struct MainFuncConstants {
    uint16_t mainMethodConstNum;

    uint16_t listClassConstNum;
    uint16_t listConstructorConstNum;

    uint16_t stringClassConstNum;
    uint16_t stringConstructorConstNum;

    uint16_t listAddConstNum;
} MainFuncConstants;


typedef struct SemanticFunc {
    const char* name;
    SemanticFuncType type;

    struct SemanticClass* owner;
    int isStatic;

    struct SemanticType* returnType;

    struct FuncDeclNode* func;
    struct ConstructorDeclNode* constructor;
    int isSemanticCreatedConstructor;

    uint16_t nameConstNum;
    uint16_t descriptorConstNum;
    uint16_t parentConstructorConstNum;

    Map parameters;
    LocalDeclaration** locals;
    uint16_t maxLocals;
    int signatureValid;

    const char* jvmName;
    const char* jvmOwnerName;
    const char* jvmDescriptor;

    uint16_t jvmOptionalCount; // счетчик гойды
    uint16_t jvmConstructorMarkers;
    const char* jvmShortDescriptor;

    SemanticVar* accessField;

    struct SemanticFunc* mainFunction;
    struct MainFuncConstants mainFuncConstants;

    int returnsListElement;

    struct SemanticCall* superCall;
} SemanticFunc;


typedef struct BaseParamSpec {
    char* name;

    SemanticType* type;
    ParamType paramType;

    ExprNode* defaultValue;

    int isListElement;
} BaseParamSpec;


typedef struct BaseFuncSpec {
    SemanticClass* owner;
    const char* name;
    
    SemanticFuncType funcType;
    SemanticType* returnType;

    const char* jvmName;
    const char* jvmOwnerName;
    const char* jvmDescriptor;

    int returnsListElement;

    BaseParamSpec params[2];
} BaseFuncSpec;



// ----область видимости----
struct LocalScope {
    Map locals; // ключ - имя переменной 
    struct LocalScope* parent;
};

struct LocalDeclaration {
    char* name;

    SemanticType* type;
    VarDeclModifier modifer;

    ForInVarNode* forInVar;
    VarDeclaratorNode* declarator;
    int isDeclared;

    ConstCheckState constCheckState;

    uint16_t jvmSlot;
};


void enterScope(SemanticContext* context, LocalScope* scope);
void leaveScope(SemanticContext* context);
int checkLocalDeclared(LocalDeclaration* local, char* id);

LocalDeclaration* findLocal(SemanticContext* context, char* id);
LocalDeclaration* registerLocal(SemanticContext* context, char* id, SemanticType* type, VarDeclModifier modifier);

int declareLocal(SemanticContext* context, char* id, SemanticType* type, VarDeclModifier modifier);
int predictLocalVars(SemanticContext* context, VarDeclNode* decl);
int addParametersToScope(SemanticContext* context, SemanticFunc* func);

// ----область видимости----


// ----анализ stmt----
int prepareForInLocals(SemanticContext* context, ForInVarNode* var, SemanticType* listType);

int analizeLocalVarDecl(SemanticContext* context, VarDeclNode* decl);
int analizeReturn(SemanticContext* context, ExprNode* expr);

int analyzeCondition(SemanticContext* context, ExprNode* expr);
int analyzeSubstatement(SemanticContext* context, StmtNode* stmt);
int analyzeLoopBody(SemanticContext* context, StmtNode* body);
int analyzeForIn(SemanticContext* context, StmtNode* stmt);

int analizeStmt(SemanticContext* context, StmtNode* stmt);

int assignLocalSlots(SemanticFunc* func);

int analyzeFuncBody(SemanticProgram* semantic, SemanticFunc* func);
int analyzeFuncBodies(SemanticProgram* semantic, Map* funcs);
// ----анализ stmt----


// ----доп анализ expr----
//----(логические)----
ExprResult boolResulFromOperands(SemanticContext* context, ExprState left, ExprState right);

ExprState analyzeEqualityOperand(SemanticContext* context, ExprNode* operand);
ExprResult analyzeComparisonOperands(SemanticContext* context, ExprNode* expr, char* op);
ExprResult analyzeLogicalOperands(SemanticContext* context, ExprNode* expr, char* op);
//----(логические)----

//----(присваивание)----
ExprResult analyzeAssignableTarget(SemanticContext* context, ExprNode* target, ClassMemberAccess access);
ExprResult checkAssignmentValue(SemanticContext* context, SemanticType* targetType, ExprResult value);
SemanticType* getCommonType(SemanticContext* context, SemanticType* left, SemanticType* right);

ExprResult analyzeAssignable(SemanticContext* context, ExprNode* expr);
ExprResult analyzeCompoundAssignment(SemanticContext* context, ExprNode* expr, ExprNodeType operation);
ExprResult analyzeIncDec(SemanticContext* context, ExprNode* operand, ExprNodeType operation);
ExprResult analyzeTernaryOperator(SemanticContext* context, ExprNode* expr, SemanticType* expectedType);
//----(присваивание)----

//----(списки)----
SemanticType* getListType(SemanticContext* context, SemanticType* elementType);
SemanticType* getListElementType(SemanticType* type);

ExprResult analyzeListLiteral(SemanticContext* context, ExprNode* expr, SemanticType* expectedType);
ExprResult analyzeListIndex(SemanticContext* context, ExprNode* expr, ClassMemberAccess access);
//----(списки)----

ExprResult analyzeTypeOperator(SemanticContext* context, ExprNode* expr);

// ----доп анализ expr----



struct ConstantsTable {
    JvmConstant* values;
};

    char* getDescriptor(SemanticType* type); 

    uint16_t add_CT(ConstantsTable* table, JvmConstant constant);
    uint16_t addUtf8_CT(ConstantsTable* table, const char* str);
    uint16_t addClass_CT(ConstantsTable* table, const char* className);
    uint16_t addStr_CT(ConstantsTable* table, const char* strConstant);
    uint16_t addNt_CT(ConstantsTable* table, const char* name, const char* descriptor);
    uint16_t addFref_CT(ConstantsTable* table, const char* className, const char* name, const char* descriptor);
    uint16_t addMref_CT(ConstantsTable* table, const char* className, const char* name, const char* descriptor);


typedef enum JvmConstantType {
    UTF8 = 1,
    INT = 3,
    LONG = 5,
    DOUBLE = 6,
    CLASS = 7,
    STR = 8,
    FREF = 9,
    MREF = 10,
    NT = 12
} JvmConstantType;


struct JvmConstant {
    JvmConstantType type;

    char* utf8Value;
    int32_t boolValue;
    int64_t longValue;
    double doubleValue;
    uint16_t constNum1;
    uint16_t constNum2;

};

JvmConstant utf8(const char* str);
JvmConstant int32(int32_t value);
JvmConstant int64(int64_t value);
JvmConstant double64(double value);
JvmConstant str(uint16_t strConstNum);
JvmConstant classConst(uint16_t classNameConstNum);
JvmConstant nt(uint16_t nameConstNum, uint16_t descriptorConstNum);
JvmConstant fref(uint16_t classConstNum, uint16_t ntConstNum);
JvmConstant mref(uint16_t classConstNum, uint16_t ntConstNum);

int equalsJC(JvmConstant constant1, JvmConstant constant2);


// Здесь могла быть реклама вашего автосервиса
int octavia_stage1(SemanticProgram* semantic);
int octavia_stage2(SemanticProgram* semantic);
int octavia_stage3(SemanticProgram* semantic);
int octavia_stage4(SemanticProgram* semantic);

void octavia_stock(SemanticProgram* semantic);


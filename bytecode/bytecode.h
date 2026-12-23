#pragma once

// Потом нормально подключить
#include <stdio.h>
#include "semantic.h"
#include "stb_ds.h"


// версия джава
#define MINOR_VERSION 0x0000
#define MAJOR_VERSION 0x0031


// Модификаторы доступа к классам и свойствам
#define ACC_PUBLIC      0x0001
#define ACC_PRIVATE     0x0002
#define ACC_STATIC      0x0008
#define ACC_FINAL       0x0010
#define ACC_SUPER       0x0020
#define ACC_ABSTRACT    0x0400


typedef struct Bytes Bytes;

void compileProgram(SemanticProgram* semanticProgram);
void compileClass(SemanticClass* semanticClass);
void compileField(FILE* file, SemanticVar* semanticVar);
void compileMethod(FILE* file, SemanticFunc* semanticFunc);
void compileMethodBody(FILE* file, SemanticFunc* semanticFunc);
void compileStmnt(Bytes* bytes, StmtNode* stmnt, SemanticFunc* semanticFunc);
void compileExpr(Bytes* bytes, ExprNode* expr);

void writeConstantPool(FILE* file, ConstantsTable* constantsTable);
void buildMethodBody(Bytes* bytes, SemanticFunc* semanticFunc);


// запись в файл строки в utf8
void constUtf8(FILE* file, char* str);
// запись в файл 4-байтного числа
void constBool(FILE* file, int value);
// запись в файл 8-байтного числа
void constLong(FILE* file, uint64_t value);
// запись в файл 8-байтного дробного числа
void constDouble(FILE* file, double value);
// запись в файл ссылку на класс
void constClass(FILE* file, uint16_t classNameConstNum);
// запись в файл ссылку на строку
void constStr(FILE* file, uint16_t strConstNum);
// запись в файл ссылку на имя и декриптор
void constNt(FILE* file, uint16_t nameConstNum, uint16_t typeConstNum);
// запись в файл ссылку на поле класса через ссылки на класс и nt
void constFref(FILE* file, uint16_t classConstNum, uint16_t ntConstNum);
// запись в файл ссылку на метод класса через ссылки на класс и nt
void constMref(FILE* file, uint16_t classConstNum, uint16_t ntConstNum);



// загружает небольшую целочисленную константу i на стек
void iconst_J(Bytes* bytes, int8_t value);

void aconst_null_J(Bytes* bytes);

// Команда bipush загружает на стек однобайтовую целую константу, sipush — двухбатовую
void bipush_J(Bytes* bytes, int8_t value);
void sipush_J(Bytes* bytes, int16_t value);

// загружают на стек целую или дробную константу из таблицы констант класса
void ldc_J(Bytes* bytes, int8_t constNum);
void ldc_w_J(Bytes* bytes, int16_t constNum);
void ldc2_w_J(Bytes* bytes, int16_t constNum);

//  загружают на стек целое число (iload) или ссылку (aload) из локальной переменной.
void iload_J(Bytes* bytes, int8_t localVarIndex);
void aload_J(Bytes* bytes, int8_t localVarIndex);

//  сохраняют целое число(istore) или ссылку (astore) с вершины стека в локальную переменную.
void istore_J(Bytes* bytes, int8_t localVarIndex);
void astore_J(Bytes* bytes, int8_t localVarIndex);

// инкремент
void iinc_J(Bytes* bytes, uint8_t localVarIndex, int8_t value);


// снимает с вершины стека содержащееся там значение. Значение может быть любым кроме long и double.
void pop_J(Bytes* bytes);
// дублирует значение, лежащее на вершине стека. Значение может быть любым кроме long и double.
void dup_J(Bytes* bytes);
// дублирует одно(для long и double) или два(для всего кроме long и double) значения, лежащие на вершине стека
void dup2_J(Bytes* bytes);
// снимает с вершины стека содержащееся там значение. одно для long и double, два для остальных.
void pop2_J(Bytes* bytes);
// дублирует верхнее значение со стека и вставляет ее на 2 значения глубже. Значение может быть любым кроме long и double.
void dup_x1_J(Bytes* bytes);
// дублирует верхнее значение со стека и вставляет ее на 3 значения глубже. Для long и double глубина будет 2.
void dup_x2_J(Bytes* bytes);
// меняет местами два верхних значений на стеке. Значение может быть любым кроме long и double.
void swap_J(Bytes* bytes);
 


// выполняет сложение двух целых чисел, лежащих на вершине стека(с их удалением оттуда) и помещает сумму на вершину стека
void iadd_J(Bytes* bytes);
// выполняет умножение двух целых чисел
void imul_J(Bytes* bytes);
// выполняет вычитание одного числа из другого
void isub_J(Bytes* bytes);
//  выполняет деление одного числа на другое
void idiv_J(Bytes* bytes);

// преобразование данных
void i2l_J(Bytes* bytes); // из int в long
void i2d_J(Bytes* bytes); // из int в double


// условный переход если сравнение целых чисел дает истину
void if_icmpeq_J(Bytes* bytes, int16_t shift); // Значение1=Значение2
void if_icmpne_J(Bytes* bytes, int16_t shift); // Значение1≠Значение2
void if_icmplt_J(Bytes* bytes, int16_t shift); // Значение2 < Значение1
void if_icmple_J(Bytes* bytes, int16_t shift); // Значение2 ≤ Значение1
void if_icmpgt_J(Bytes* bytes, int16_t shift); // Значение2 > Значение1
void if_icmpge_J(Bytes* bytes, int16_t shift); // Значение2 ≥ Значение1

// перейти, если сравнение целого числа с нулем дает истину
void ifeq_J(Bytes* bytes, int16_t shift); // Значение = 0
void ifne_J(Bytes* bytes, int16_t shift); // Значение ≠ 0
void iflt_J(Bytes* bytes, int16_t shift); // Значение < 0
void ifle_J(Bytes* bytes, int16_t shift); // Значение ≤ 0
void ifgt_J(Bytes* bytes, int16_t shift); // Значение > 0
void ifge_J(Bytes* bytes, int16_t shift); // Значение ≥ 0

// перейти, если сравнение ссылок верно
void if_acmpeq_J(Bytes* bytes, int16_t shift); // Ссылка1 = Ссылка2
void if_acmpne_J(Bytes* bytes, int16_t shift); // Ссылка1 ≠ Ссылка2

// осуществляет безусловный переход на указанное смещение от текущей команды
void goto_J(Bytes* bytes, int16_t shift);

// перейти, если это null
void ifnull_J(Bytes* bytes, int16_t shift);
void ifnonnull_J(Bytes* bytes, int16_t shift);

// ничего не выполняет
void nop_J(Bytes* bytes);


// тут может быть работа с массивом или ваша реклама
void anewarray_J(Bytes* bytes, int16_t classConstNum); // создать массив
void arraylength_J(Bytes* bytes);   // длина массива
void aaload_J(Bytes* bytes);        // получить ссылку на массив
void aastore_J(Bytes* bytes);       // записать ссылку на массив



// создает объект заданного типа в области динамически выделяемой памяти и помещает ссылку на него на вершину стека
void new_J(Bytes* bytes, int16_t classConstNum);
// получает значение поля объекта
void getfield_J(Bytes* bytes, int16_t constFrefNum);
// устанавливает значение поля объекта
void putfield_J(Bytes* bytes, int16_t constFrefNum);
// получить статическое поле класса и кладет его не стек
void getstatic_J(Bytes* bytes, int16_t constFrefNum);
// записывает значение в статическое поле класса 
void putstatic_J(Bytes* bytes, int16_t constFrefNum);
// проверяет, является ли ссылка на объект экземпляром заданного класса
void instanceof_J(Bytes* bytes, int16_t classConstNum);
// проверяет, является ли ссылка на объект экземпляром заданного класса, если ссылка null, то выбрасывается исключение
void checkcast_J(Bytes* bytes, int16_t classConstNum);


// вызывает метод экземпляра класса
void invokevirtual_J(Bytes* bytes, int16_t constMrefNum);
// вызывает специальный метод экземпляра класса: для вызовов конструкторов
void invokespecial_J(Bytes* bytes, int16_t constMrefNum);
// вызывает статический метод класса
void invokestatic_J(Bytes* bytes, int16_t constMrefNum);

// завершает выполнение текущего метода с возвращением целого числа (ireturn), либо ссылки на объект (areturn)
void ireturn_J(Bytes* bytes);
void areturn_J(Bytes* bytes);
// завершает выполнение текущего метода
void return_J(Bytes* bytes);


// записывает в файл 1 байт
void appendByte_BC(FILE* file, uint8_t value);
// записывает в файл 2 байта
void appendTwoByte_BC(FILE* file, uint16_t value);
// записывает в файл 4 байта
void appendFourByte_BC(FILE* file, uint32_t value);
// записывает в файл 8 байт
void appendEightByte_BC(FILE* file, uint64_t value);


struct Bytes {
    uint8_t* values;
};

// возращает текущее кол-во байт в буфере
int size_B(Bytes bytes);
// добавляет 1 байт в буфер
void appendByte_B(Bytes* bytes, uint8_t value);
// добавляет 2 байта в буфер
void appendTwoByte_B(Bytes* bytes, uint16_t value);
// добавляет 4 байта в буфер
void appendFourByte_B(Bytes* bytes, uint32_t value);
// добавляет 8 байт в буфер
void appendEightByte_B(Bytes* bytes, uint64_t value);
// добавляет в конец все байты из bytes в this
void append_B(Bytes* this, Bytes* bytes);
// записывает в файл все байты из буфера
void write_B(Bytes bytes, FILE* file);
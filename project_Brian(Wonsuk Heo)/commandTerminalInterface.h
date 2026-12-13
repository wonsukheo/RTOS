// CommandTerminalInterface
// Embedded I (by Jimmie B Davis) & RTOS (by Jason Losh)

// Student Name: WON(Brian) HEO, 11/2026

//-----------------------------------------------------------------------------
// Hardware Target
//-----------------------------------------------------------------------------
// Target uC:       TM4C123GH6PM
// System Clock:    40 MHz

#ifndef COMMANDTERMINALINTERFACE_H_
#define COMMANDTERMINALINTERFACE_H_

//-----------------------------------------------------------------------------
// Device includes, defines, and assembler directives, Variables
//-----------------------------------------------------------------------------
#include <stdint.h>
#include <stdbool.h>

#define MAX_CHARS 64
#define MAX_FIELDS 5

typedef struct _USER_DATA {
    char buffer[MAX_CHARS];
    uint8_t fieldCount;
    uint8_t fieldPosition[MAX_FIELDS];
    char fieldType[MAX_FIELDS];
} USER_DATA;

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------
int myStrCmp(const char* str1, const char* str2);
char* myStrncpy(char* dest, const char* src, uint8_t len);
int myStrLen(const char* str);
bool isCommand(USER_DATA* data, const char command[], uint8_t minArguments);

uint8_t getFieldCount(USER_DATA* data);
char* getFieldString(USER_DATA* data, uint8_t fieldNumber);
uint32_t getFieldInteger(USER_DATA* data, uint8_t fieldNumber);
void delimeterParseFields(USER_DATA* data);
void tokenParseFields(USER_DATA* data);

#endif 

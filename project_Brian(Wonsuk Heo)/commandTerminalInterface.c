// CommandTerminalInterface
// Embedded I (by Jimmie B Davis) & RTOS (by Jason Losh)

// Student Name: WON(Brian) HEO, 11/2026

//-----------------------------------------------------------------------------
// Hardware Target
//-----------------------------------------------------------------------------
// Target uC:       TM4C123GH6PM
// System Clock:    40 MHz

//-----------------------------------------------------------------------------
// Device includes, defines, and assembler directives, Variables
//-----------------------------------------------------------------------------
#include "commandTerminalInterface.h"

//-----------------------------------------------------------------------------
// Subroutines
//-----------------------------------------------------------------------------

// case in-sensitive
int myStrCmp(const char* str1, const char* str2)
{
    const char* p1 = str1;
    const char* p2 = str2;

    if (!p1 || !p2) return 0;

    while (*p1 != '\0' && *p2 != '\0') {
        char c1 = (*p1 >= 'A' && *p1 <= 'Z') ? (*p1 + 32) : *p1;
        char c2 = (*p2 >= 'A' && *p2 <= 'Z') ? (*p2 + 32) : *p2;
        if (c1 != c2) return 0;

        p1++;
        p2++;
    }
  
    return (*p1 - *p2 == 0) ? 1 : 0;
}

char* myStrncpy(char* dest, const char* src, uint8_t len)
{
    if (len == 0) return dest;

    char* dest_p = dest;
    const char* p = src;
    int i = 0;

    while (i < len - 1 && *p != '\0') {
        *dest++ = *p++;
        i++;
    }
    *dest = '\0';
    
    return dest_p;
}

int myStrLen(const char* str)
{
    const char* p = str;

    while (*p != '\0') {
        p++;
    }
  
    return (p - str); 
}

bool isCommand(USER_DATA* data, const char* command, uint8_t minArguments)
{
    if (data->fieldCount == 0) {
        return false;
    }
    char* str = getFieldString(data, 0);

    if (myStrCmp(str, command)) {   // TRUE
        if ((data->fieldCount - 1) >= minArguments) return 1;
    }
    
    return 0;
}

uint8_t getFieldCount(USER_DATA* data)
{
    return data->fieldCount;
}

// field 0: command, 1: 1st argument
char* getFieldString(USER_DATA* data, uint8_t fieldNumber)
{
    if (fieldNumber >= data->fieldCount || data->fieldType[fieldNumber] != 'a') {
        return 0;
    }
    uint8_t i = data->fieldPosition[fieldNumber];
    return &(data->buffer[i]);
}

// RTOS UPGRADED: HEX (0x|0X) enabled
// 0-indexed, convert numeric str to uint32_t
uint32_t getFieldInteger(USER_DATA* data, uint8_t fieldNumber)
{
    if (fieldNumber >= data->fieldCount || data->fieldType[fieldNumber] != 'n') {
        return 0;
    }
    uint8_t index = data->fieldPosition[fieldNumber];
    char* str = &(data->buffer[index]);
    uint32_t val = 0;

    if (str[0] == '0' && (str[1] == 'x' || str[1] == 'X')) {
        str += 2;
        while (*str != '\0') {
            if (*str >= '0' && *str <= '9') {
                val = (val << 4) | (*str - '0');
            } else if (*str >= 'a' && *str <= 'f') {
                val = (val << 4) | (*str - 'a' + 10);
            } else if (*str >= 'A' && *str <= 'F') {
                val = (val << 4) | (*str - 'A' + 10);
            } else {
                break;
            }
            str++;
        }
    } else {    // DECIMAL
        while (*str >= '0' && *str <= '9') {
            val = (val * 10) + (*str - '0');
            str++;
        }
    }
    return val;
}

// USED IN RTOS, covers "flash4hz, proc_name &"
void delimeterParseFields(USER_DATA* data)
{
    bool isWord = false;
    data->fieldCount = 0;
    data->buffer[MAX_CHARS - 1] = '\0';     // safe-guard buffer overrun
    int i = 0;

    for (i = 0; i < MAX_CHARS; i++) {
        char c = data->buffer[i];
        if (c == '\0') return;

        bool isAlpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                        || (c == '&');
        bool isNum = (c >= '0' && c <= '9');

        if (isAlpha || isNum) {
            if (!isWord) {
                if (data->fieldCount < MAX_FIELDS) {
                    data->fieldType[data->fieldCount] = isNum ? 'n' : 'a';
                    data->fieldPosition[data->fieldCount++] = i;
                }
                isWord = true;
            }
        } else {    // Delimeter
            if (isWord) {
                data->buffer[i] = '\0';
                isWord = false;
            }
        }
    }
}

// USED IN EMBEDDED 1, process string in-place
// hyphen, comma, period is not processed
void tokenParseFields(USER_DATA* data) 
{
    uint32_t i;
    uint8_t prevField = 'd';
    //data->fieldCount = 0;

    char readChar;

    for (i = 0; i < MAX_CHARS; i++) {
        readChar = data->buffer[i];
  
        if (readChar == '\0') return;
        // ALPHA & '&'
        if ((readChar >= 'a' && readChar <= 'z') || 
           (readChar >= 'A' && readChar <= 'Z') ||
           (readChar == '&')) {
            if (prevField != 'a') {
                if (data->fieldCount < MAX_FIELDS) {
                    data->fieldType[data->fieldCount] = 'a';
                    data->fieldPosition[data->fieldCount++] = i;
                }
                prevField = 'a';
            }
        } // NUMERIC
        else if (readChar >= '0' && readChar <= '9') {
            if (prevField != 'n') {
                if (data->fieldCount < MAX_FIELDS) {
                    data->fieldType[data->fieldCount] = 'n';
                    data->fieldPosition[data->fieldCount++] = i;
                }
                prevField = 'n';
            }
        } // DELIMETER
        else {
            if (prevField != 'd') {
                data->buffer[i] = '\0';
                prevField = 'd';
            }   
        }
    }
    return ;
}

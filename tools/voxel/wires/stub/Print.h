#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
class __FlashStringHelper;
class String : public std::string { using std::string::string; };
class Print {
public:
    virtual ~Print() {}
    virtual size_t write(uint8_t) = 0;
    void print(const char*) {}
    void print(const String&) {}
    void print(const __FlashStringHelper*) {}
};

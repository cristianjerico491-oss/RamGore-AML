#ifndef __LOGGER_H
#define __LOGGER_H

class ILogger
{
public:
    virtual void SetTag(const char* szTag) = 0;
    virtual void Info(const char* szMessage, ...) = 0;
    virtual void Error(const char* szMessage, ...) = 0;
};

extern ILogger* logger;

#endif // __LOGGER_H

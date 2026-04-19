#pragma once
#include <cstdint>
#include <cstring>
#include "ServerConfig.h"

class Packet
{
public:
    Packet() : _readPos(PACKET_HEADER_SIZE), _writePos(PACKET_HEADER_SIZE)
    {
        memset(_buffer, 0, sizeof(_buffer));
    }
    ~Packet() = default;

    void Clear()
    {
        _readPos  = PACKET_HEADER_SIZE;
        _writePos = PACKET_HEADER_SIZE;
    }

    void     SetType(uint8_t type)  { _buffer[2] = static_cast<char>(type); }
    uint8_t  GetType()        const { return static_cast<uint8_t>(_buffer[2]); }

    int   GetDataSize()          const { return _writePos; }
    char* GetBufferPtr()               { return _buffer; }
    int   GetRemainingReadSize() const { return _writePos - _readPos; }

    void EncodeHeader()
    {
        _buffer[0] = static_cast<char>(dfPACKET_CODE);
        _buffer[1] = static_cast<char>(_writePos - PACKET_HEADER_SIZE);
    }

    int PutData(const char* src, int size)
    {
        if (size <= 0 || _writePos + size > MAXPAYLOAD) return 0;
        memcpy(_buffer + _writePos, src, size);
        _writePos += size;
        return size;
    }

    int GetData(char* dest, int size)
    {
        if (size <= 0 || _readPos + size > _writePos) return 0;
        memcpy(dest, _buffer + _readPos, size);
        _readPos += size;
        return size;
    }

    Packet& operator<<(int8_t   value) { PutData(reinterpret_cast<const char*>(&value), sizeof(value)); return *this; }
    Packet& operator<<(uint8_t  value) { PutData(reinterpret_cast<const char*>(&value), sizeof(value)); return *this; }
    Packet& operator<<(int16_t  value) { PutData(reinterpret_cast<const char*>(&value), sizeof(value)); return *this; }
    Packet& operator<<(uint16_t value) { PutData(reinterpret_cast<const char*>(&value), sizeof(value)); return *this; }
    Packet& operator<<(int32_t  value) { PutData(reinterpret_cast<const char*>(&value), sizeof(value)); return *this; }
    Packet& operator<<(uint32_t value) { PutData(reinterpret_cast<const char*>(&value), sizeof(value)); return *this; }
    Packet& operator<<(int64_t  value) { PutData(reinterpret_cast<const char*>(&value), sizeof(value)); return *this; }
    Packet& operator<<(float    value) { PutData(reinterpret_cast<const char*>(&value), sizeof(value)); return *this; }

    Packet& operator>>(int8_t&   value) { GetData(reinterpret_cast<char*>(&value), sizeof(value)); return *this; }
    Packet& operator>>(uint8_t&  value) { GetData(reinterpret_cast<char*>(&value), sizeof(value)); return *this; }
    Packet& operator>>(int16_t&  value) { GetData(reinterpret_cast<char*>(&value), sizeof(value)); return *this; }
    Packet& operator>>(uint16_t& value) { GetData(reinterpret_cast<char*>(&value), sizeof(value)); return *this; }
    Packet& operator>>(int32_t&  value) { GetData(reinterpret_cast<char*>(&value), sizeof(value)); return *this; }
    Packet& operator>>(uint32_t& value) { GetData(reinterpret_cast<char*>(&value), sizeof(value)); return *this; }
    Packet& operator>>(int64_t&  value) { GetData(reinterpret_cast<char*>(&value), sizeof(value)); return *this; }
    Packet& operator>>(float&    value) { GetData(reinterpret_cast<char*>(&value), sizeof(value)); return *this; }

private:
    char _buffer[MAXPAYLOAD];
    int  _readPos;
    int  _writePos;
};

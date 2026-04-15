#pragma once
#include <algorithm>
#include <atomic>
#include <memory>
#include "ServerConfig.h"

class RingBuffer
{
public:
	RingBuffer();
	RingBuffer(int iBufferSize);
	~RingBuffer();

	int GetBufferSize(void);
	int GetUseSize(void);
	int GetFreeSize(void);
	int Enqueue(const char* chpData, int size);
	int Dequeue(char* chpDest, int iSize);
	int Peek(char* chpDest, int iSize);
	void ClearBuffer(void);


	int DirectEnqueueSize(void);
	int DirectDequeueSize(void);
	int MoveRear(int iSize);
	int MoveFront(int iSize);
	char* GetFrontBufferPtr(void);
	char* GetRearBufferPtr(void);
	char* GetBufferStartPtr(void);


private:
	std::unique_ptr<char[]> m_pBuffer;
	int m_iBufferSize;
	std::atomic<int> m_iFront;
	std::atomic<int> m_iRear;

};

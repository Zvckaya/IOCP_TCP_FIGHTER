#include "Ringbuffer.h"
#include <cstring>

RingBuffer::RingBuffer(void) :m_pBuffer(nullptr), m_iBufferSize(0), m_iFront(0), m_iRear(0)
{
	std::make_unique<char[]>(10000);
}

RingBuffer::RingBuffer(int iBufferSize) :m_pBuffer(nullptr), m_iBufferSize(0), m_iFront(0), m_iRear(0)
{
	std::make_unique<char[]>(iBufferSize);
}

RingBuffer::~RingBuffer(void) {

}



int RingBuffer::GetBufferSize(void) {
	return m_iBufferSize;
}

int RingBuffer::GetUseSize(void) {
	if (m_iRear >= m_iFront) {
		return m_iRear - m_iFront;
	}
	else
	{
		//뒤집힌 경우 (전체크기 - front) + rear
		return (m_iBufferSize - m_iFront) + m_iRear;
	}
}

int RingBuffer::GetFreeSize(void) {
	int useSize = GetUseSize();
	return (m_iBufferSize - 1) - useSize;
}

int RingBuffer::Enqueue(const char* chpData, int iSize) {
	int freeSize = GetFreeSize(); //남은 크기를 구함 

	if (iSize > freeSize) { //남은크기가 더 적으면 
		iSize = freeSize; //isize는 남은크기만큼 
	}
	if (iSize <= 0) return 0;

	int linearFreeSize = m_iBufferSize - m_iRear; //rear가 끝까지 얼마나 남았는지 확인 

	if (iSize <= linearFreeSize) { //널널하면 
		memcpy(m_pBuffer.get() + m_iRear, chpData, iSize); //memcpy
	}
	else { //안 널널하면 
		memcpy(m_pBuffer.get() + m_iRear, chpData, linearFreeSize); //앞부분 복사
		memcpy(m_pBuffer.get() , chpData + linearFreeSize, iSize - linearFreeSize); //나머지
	}

	m_iRear = (m_iRear + iSize) % m_iBufferSize; //rear 이동 

	return iSize; //복사한 만큼 이동함 
}

int RingBuffer::Dequeue(char* chpDest, int iSize) {

	int useSize = GetUseSize();

	if (iSize > useSize) {
		iSize = useSize;
	}

	if (iSize <= 0)return 0;

	int linearuseSize = m_iBufferSize - m_iFront; //시작부터 끝까지 

	if (iSize <= linearuseSize) {
		memcpy(chpDest, m_pBuffer.get()+m_iFront, iSize);
	}
	else {
		memcpy(chpDest, m_pBuffer.get() + m_iFront, linearuseSize);
		memcpy(chpDest + linearuseSize, m_pBuffer.get(), iSize - linearuseSize);
	}

	m_iFront = (m_iFront + iSize) % m_iBufferSize;

	return iSize;

}

int RingBuffer::Peek(char* chpDest, int iSize)
{
	int useSize = GetUseSize();

	if (iSize > useSize)
	{
		iSize = useSize;
	}

	if (iSize <= 0) return 0;

	int linearUseSize = m_iBufferSize - m_iFront;

	if (iSize <= linearUseSize)
	{
		memcpy(chpDest, m_pBuffer.get()+m_iFront, iSize);
	}
	else
	{
		memcpy(chpDest, m_pBuffer.get() + m_iFront, linearUseSize);
		memcpy(chpDest + linearUseSize, m_pBuffer.get() , iSize - linearUseSize);
	}

	// Front 이동 없음 (단순 확인용)
	return iSize;
}

void RingBuffer::ClearBuffer(void)
{
	m_iFront = 0;
	m_iRear = 0;
}

int RingBuffer::DirectEnqueueSize(void)
{

	if (m_iRear >= m_iFront)
	{
		int size = m_iBufferSize - m_iRear;
		if (m_iFront == 0)
		{
			return size - 1;
		}
		return size;
	}
	else
	{
		return (m_iFront - m_iRear) - 1;
	}
}

int RingBuffer::DirectDequeueSize(void)
{

	if (m_iRear >= m_iFront)
	{
		return m_iRear - m_iFront;
	}

	else
	{
		return m_iBufferSize - m_iFront;
	}
}

int RingBuffer::MoveRear(int iSize)
{
	m_iRear = (m_iRear + iSize) % m_iBufferSize;
	return iSize;
}

int RingBuffer::MoveFront(int iSize)
{
	m_iFront = (m_iFront + iSize) % m_iBufferSize;
	return iSize;
}

char* RingBuffer::GetFrontBufferPtr(void)
{
	return m_pBuffer.get()+m_iFront;
}

char* RingBuffer::GetRearBufferPtr(void)
{
	return m_pBuffer.get()+m_iRear;
}
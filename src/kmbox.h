#pragma once
#include <windows.h>
#include <cstdio>

// KMBox B+ / Makcu over serial. The game PC sees an ordinary HID mouse;
// the cheat PC sends relative counts. Firmware that speaks the binary
// protocol instead: replace move() with the packed frame, same call site.
class KmBox
{
public:
    KmBox() = default;
    ~KmBox() { close(); }
    KmBox(const KmBox&) = delete;
    KmBox& operator=(const KmBox&) = delete;

    bool open(const char* comPort)
    {
        m_h = CreateFileA(comPort, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                          OPEN_EXISTING, 0, nullptr);
        if (m_h == INVALID_HANDLE_VALUE)
            return false;

        DCB dcb{};
        dcb.DCBlength = sizeof(dcb);
        if (!GetCommState(m_h, &dcb)) {
            close();
            return false;
        }
        dcb.BaudRate = CBR_115200;
        dcb.ByteSize = 8;
        dcb.Parity = NOPARITY;
        dcb.StopBits = ONESTOPBIT;
        dcb.fDtrControl = DTR_CONTROL_ENABLE;
        dcb.fRtsControl = RTS_CONTROL_ENABLE;
        if (!SetCommState(m_h, &dcb)) {
            close();
            return false;
        }

        COMMTIMEOUTS to{};
        to.WriteTotalTimeoutConstant = 5;
        to.ReadTotalTimeoutConstant = 5;
        SetCommTimeouts(m_h, &to);
        return true;
    }

    void close()
    {
        if (m_h && m_h != INVALID_HANDLE_VALUE)
            CloseHandle(m_h);
        m_h = INVALID_HANDLE_VALUE;
    }

    bool ready() const { return m_h && m_h != INVALID_HANDLE_VALUE; }

    bool move(int dx, int dy)
    {
        if (!ready())
            return false;
        char buf[64];
        const int n = std::snprintf(buf, sizeof(buf), "km.move(%d,%d)\r\n", dx, dy);
        if (n <= 0)
            return false;
        DWORD written = 0;
        return WriteFile(m_h, buf, static_cast<DWORD>(n), &written, nullptr) != 0;
    }

private:
    HANDLE m_h = INVALID_HANDLE_VALUE;
};

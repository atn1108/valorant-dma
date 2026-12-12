#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include <cstdio>

#include "vmmdll.h"

// UE TArray<T> { T* Data; int32 Num; int32 Max; }
struct TArray
{
    uint64_t data = 0;
    int32_t  num  = 0;
    int32_t  max  = 0;
};
static_assert(sizeof(TArray) == 0x10);

class Dma
{
public:
    Dma() = default;
    ~Dma() { close(); }
    Dma(const Dma&) = delete;
    Dma& operator=(const Dma&) = delete;

    // args: {"exe", "-device", "FPGA"} - see README
    bool open(const std::vector<const char*>& args)
    {
        m_h = VMMDLL_Initialize(static_cast<DWORD>(args.size()),
                                const_cast<LPSTR*>(args.data()));
        if (!m_h)
            return false;
        VMMDLL_InitializePlugins(m_h);   // memmap + symbols
        return true;
    }

    void close()
    {
        if (m_h)
            VMMDLL_Close(m_h);
        m_h = nullptr;
        m_pid = 0;
        m_base = 0;
    }

    bool attach(const char* procName)
    {
        if (!m_h)
            return false;
        DWORD pid = 0;
        if (!VMMDLL_PidGetFromName(m_h, procName, &pid) || !pid)
            return false;
        m_pid = pid;
        // older builds: VMMDLL_ProcessGetModuleBase (no U suffix)
        if (!VMMDLL_ProcessGetModuleBaseU(m_h, pid,
                                          const_cast<LPSTR>(procName), &m_base))
            return false;
        return m_base != 0;
    }

    bool ready() const { return m_h && m_pid && m_base; }
    DWORD pid() const { return m_pid; }
    uint64_t base() const { return m_base; }

    bool read(uint64_t va, void* buf, size_t size) const
    {
        if (!ready() || !va || !size)
            return false;
        DWORD got = 0;
        if (!VMMDLL_MemReadEx(m_h, m_pid, va, static_cast<PBYTE>(buf),
                              static_cast<DWORD>(size), &got,
                              VMMDLL_FLAG_NOCACHE))
            return false;
        return got == static_cast<DWORD>(size);
    }

    template <typename T>
    T rd(uint64_t va) const
    {
        T v{};
        read(va, &v, sizeof(T));
        return v;
    }

    template <typename T>
    std::vector<T> read_array(uint64_t va, int cap = 1024) const
    {
        TArray a{};
        if (!read(va, &a, sizeof(a)))
            return {};
        if (a.num <= 0 || a.num > cap || !a.data)
            return {};
        std::vector<T> out(static_cast<size_t>(a.num));
        if (!read(a.data, out.data(), sizeof(T) * out.size()))
            return {};
        return out;
    }

    // UE FString: TArray<wchar_t>; Len counts the null
    std::string read_fstring(uint64_t va) const
    {
        const uint64_t data = rd<uint64_t>(va);
        const uint32_t len  = rd<uint32_t>(va + 8);
        if (!data || len == 0 || len > 128)
            return {};
        std::wstring buf(len, L'\0');
        if (!read(data, buf.data(), sizeof(wchar_t) * len))
            return {};
        std::string s;
        s.reserve(len);
        for (wchar_t c : buf) {
            if (!c)
                break;
            s.push_back(c < 128 ? static_cast<char>(c) : '?');
        }
        return s;
    }

    // raw byte-pattern find over a VA range (VMMDLL_MemSearch)
    uint64_t find(uint64_t begin, uint64_t size,
                  const std::vector<uint8_t>& pat) const
    {
        uint64_t hit = 0;
        if (!ready() || pat.empty())
            return 0;
        if (VMMDLL_MemSearch(m_h, m_pid, begin, size,
                             const_cast<PBYTE>(pat.data()), pat.size(),
                             &hit) != 1)
            return 0;
        return hit;
    }

private:
    VMM_HANDLE m_h = nullptr;
    DWORD      m_pid = 0;
    uint64_t   m_base = 0;
};

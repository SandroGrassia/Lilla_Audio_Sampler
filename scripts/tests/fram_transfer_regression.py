"""Verify the production two-chip FRAM driver against the Teensy Wire payload limit."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DRIVER = ROOT / 'lib/LillaFRAM_2x512'
wire = r'''
#pragma once
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>

#define BUFFER_LENGTH 136
struct Bus
{
    std::array<uint8_t, 131072> memory{};
    uint8_t tx[BUFFER_LENGTH]{};
    unsigned chip = 0, cursor = 0, used = 0, remaining = 0, transactions = 0;
    bool short_read = false, short_write = false;
    void beginTransmission(unsigned device) { chip = device - 0x50; assert(chip < 2); used = 0; }
    size_t write(uint8_t value) { assert(used < BUFFER_LENGTH); tx[used++] = value; return 1; }
    size_t write(const uint8_t *data, size_t count)
    {
        const size_t accepted = std::min(count, size_t(BUFFER_LENGTH - used)) - unsigned(short_write);
        std::memcpy(tx + used, data, accepted);
        used += accepted;
        return accepted;
    }
    uint8_t endTransmission(bool = true)
    {
        assert(used >= 2);
        ++transactions;
        cursor = tx[0] * 256u + tx[1];
        assert(cursor + used - 2 <= 65536);
        std::memcpy(memory.data() + chip * 65536 + cursor, tx + 2, used - 2);
        return 0;
    }
    uint8_t requestFrom(unsigned device, unsigned count)
    {
        assert(device == 0x50 + chip && count <= BUFFER_LENGTH && cursor + count <= 65536);
        return remaining = count - unsigned(short_read);
    }
    int read() { assert(remaining); --remaining; return memory[chip * 65536 + cursor++]; }
};
inline Bus Wire2;
'''
checks = r'''
#include "LillaFRAM_2x512.h"
#include <vector>
int main()
{
    LillaFRAM_2x512 fram;
    for (auto [address, size] : {std::pair{0u, 65536u}, {0u, 131072u}, {123u, 256u}, {65533u, 200u}, {131071u, 1u}})
    {
        Wire2.memory.fill(0x55);
        std::vector<uint8_t> in(size), out(size);
        for (unsigned i = 0; i < size; ++i) { in[i] = uint8_t(i / 65536 + 3*i + 7); }
        assert(fram.writeArray(address, size, in.data()) == 0);
        assert(std::equal(in.begin(), in.end(), Wire2.memory.begin() + address));
        assert(fram.readArray(address, size, out.data()) == 0 && out == in);
        if (address > 0)
        {
            assert(Wire2.memory[address - 1] == 0x55);
        }
        if (address + size < Wire2.memory.size())
        {
            assert(Wire2.memory[address + size] == 0x55);
        }
    }
    uint8_t byte = 0;
    const auto transactions = Wire2.transactions;
    assert(fram.writeArray(131071, 2, &byte) != 0 && fram.readArray(0, 0, &byte) != 0);
    assert(Wire2.transactions == transactions);
    Wire2.short_write = true;
    assert(fram.writeArray(10, 1, &byte) != 0);
    Wire2.short_write = false;
    Wire2.short_read = true;
    assert(fram.readArray(10, 1, &byte) != 0);
    Wire2.short_read = false;
    assert(fram.writeArray(10, 1, &byte) == 0 && fram.readArray(10, 1, &byte) == 0);
}
'''
compiler = shutil.which('g++') or r'C:\msys64\ucrt64\bin\g++.exe'
env = os.environ.copy()
env['PATH'] = str(Path(compiler).parent) + os.pathsep + env.get('PATH', '')
with tempfile.TemporaryDirectory(prefix='lilla-fram-transfer-') as name:
    folder = Path(name)
    (folder / 'Wire.h').write_text(wire, encoding='utf-8')
    (folder / 'config.h').touch()
    (folder / 'Arduino.h').write_text(r'''
#pragma once
#include <cstdint>
using byte = uint8_t;
#define F(x) x
#define HEX 16
struct SerialStub { template<class... T> void print(T...) {} template<class... T> void println(T...) {} };
inline SerialStub Serial;
''', encoding='utf-8')
    (folder / 'check.cpp').write_text(checks, encoding='utf-8')
    binary = folder / 'check.exe'
    subprocess.run([compiler, '-std=c++20', '-Wall', '-Wextra', '-Werror', '-I'+str(folder), '-I'+str(DRIVER),
                    str(DRIVER / 'LillaFRAM_2x512.cpp'), str(folder / 'check.cpp'), '-o', str(binary)], check=True, env=env)
    subprocess.run([str(binary)], check=True, env=env)

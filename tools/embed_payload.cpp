#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "setup_resources.hpp"

namespace {

bool ReadBytes(const wchar_t* path, std::vector<BYTE>& bytes) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(file, &size) != FALSE && size.QuadPart > 0 &&
              size.QuadPart <= static_cast<LONGLONG>(MAXDWORD);
    if (ok) {
        bytes.resize(static_cast<size_t>(size.QuadPart));
        DWORD total = 0;
        while (total < bytes.size()) {
            DWORD read = 0;
            const size_t remaining = bytes.size() - total;
            const DWORD chunk = static_cast<DWORD>(
                (std::min)(remaining, static_cast<size_t>(64U * 1024U)));
            if (!ReadFile(file, bytes.data() + total, chunk, &read, nullptr) || read == 0) {
                ok = false;
                break;
            }
            total += read;
        }
    }
    CloseHandle(file);
    return ok;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) {
        std::fwprintf(stderr, L"usage: setup_payload_embed.exe <setup.exe> <segah.exe>\n");
        return 2;
    }

    std::vector<BYTE> payload;
    if (!ReadBytes(argv[2], payload)) {
        std::fwprintf(stderr, L"cannot read payload: %s (error %lu)\n", argv[2], GetLastError());
        return 3;
    }

    HANDLE update = BeginUpdateResourceW(argv[1], FALSE);
    if (update == nullptr) {
        std::fwprintf(stderr, L"cannot open setup image: %s (error %lu)\n", argv[1],
                      GetLastError());
        return 4;
    }

    if (!UpdateResourceW(update, MAKEINTRESOURCEW(10),
                         MAKEINTRESOURCEW(segah::setup::kPayloadResourceId), 0, payload.data(),
                         static_cast<DWORD>(payload.size()))) {
        const DWORD error = GetLastError();
        EndUpdateResourceW(update, TRUE);
        std::fwprintf(stderr, L"cannot add payload resource (error %lu)\n", error);
        return 5;
    }

    if (!EndUpdateResourceW(update, FALSE)) {
        std::fwprintf(stderr, L"cannot commit payload resource (error %lu)\n", GetLastError());
        return 6;
    }
    return 0;
}

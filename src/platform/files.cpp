// Files
struct FileError {
    DWORD code = 0;       // what Windows said, 0 if the file is only the wrong size
    uint64_t size = 0;
};
// A whole file of up to `most` bytes. An empty one counts as an error.
std::expected<std::string, FileError> ReadWholeFile(const std::wstring& path, uint64_t most) {
    const wil::unique_hfile file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file) return std::unexpected(FileError{GetLastError()});
    LARGE_INTEGER length = {};
    if (!GetFileSizeEx(file.get(), &length)) return std::unexpected(FileError{GetLastError()});
    const uint64_t size = static_cast<uint64_t>(length.QuadPart);
    if (size == 0 || size > most) return std::unexpected(FileError{0, size});
    std::string bytes(static_cast<size_t>(size), '\0');
    DWORD got = 0;
    if (!ReadFile(file.get(), bytes.data(), static_cast<DWORD>(size), &got, nullptr)) return std::unexpected(FileError{GetLastError(), size});
    if (got != size) return std::unexpected(FileError{0, size});
    return bytes;
}
// Calls `each` with every file in a folder that fits the pattern.
template <class Each>
void ForEachFile(const std::wstring& pattern, Each each) {
    WIN32_FIND_DATAW found = {};
    const wil::unique_hfind find(FindFirstFileW(pattern.c_str(), &found));
    if (!find) return;
    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) each(found);
    } while (FindNextFileW(find.get(), &found));
}


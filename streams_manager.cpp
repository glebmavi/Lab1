#include <windows.h>
#include <iostream>
#include <string>
#include <vector>

static std::wstring Utf8ToW(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static std::string WToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

class NTFSStreamManager {
    std::wstring baseFileW;

    std::wstring StreamPathW(const std::string& streamName) const {
        return baseFileW + L":" + Utf8ToW(streamName);
    }

public:
    NTFSStreamManager(const std::string& fileName) : baseFileW(Utf8ToW(fileName)) {}

    bool CreateStream(const std::string& streamName) {
        std::wstring path = StreamPathW(streamName);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            DWORD err = GetLastError();
            if (err == ERROR_FILE_EXISTS) {
                std::cout << "Stream already exists: " << streamName << "\n";
                return false;
            }
            std::cout << "Error creating stream: " << err << "\n";
            return false;
        }
        CloseHandle(h);
        std::cout << "Stream '" << streamName << "' created\n";
        return true;
    }

    bool WriteToStream(const std::string& streamName, const std::string& data) {
        std::wstring path = StreamPathW(streamName);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            std::cout << "Error creating stream: " << GetLastError() << "\n";
            return false;
        }
        DWORD written = 0;
        BOOL ok = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
        CloseHandle(h);
        if (ok && written == static_cast<DWORD>(data.size())) {
            std::cout << "Wrote " << written << " bytes to '" << streamName << "'\n";
            return true;
        }
        std::cout << "Error writing to stream\n";
        return false;
    }

    std::string ReadFromStream(const std::string& streamName) {
        std::wstring path = StreamPathW(streamName);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            std::cout << "Error opening stream for reading: " << GetLastError() << "\n";
            return {};
        }

        LARGE_INTEGER li{};
        if (!GetFileSizeEx(h, &li)) { CloseHandle(h); return {}; }
        if (li.QuadPart <= 0) { CloseHandle(h); return {}; }

        size_t size = static_cast<size_t>(li.QuadPart);
        std::vector<char> buf(size + 1);
        DWORD read = 0;
        BOOL ok = ReadFile(h, buf.data(), static_cast<DWORD>(size), &read, nullptr);
        CloseHandle(h);
        if (!ok) return {};
        buf[read] = '\0';
        return std::string(buf.data(), read);
    }

    bool AppendToStream(const std::string& streamName, const std::string& data) {
        std::wstring path = StreamPathW(streamName);
        HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, 0, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            std::cout << "Error opening stream for append: " << GetLastError() << "\n";
            return false;
        }
        DWORD written = 0;
        BOOL ok = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
        CloseHandle(h);
        return ok && written == static_cast<DWORD>(data.size());
    }

    // 64-bit stream size
    ULONGLONG GetStreamSize(const std::string& streamName) {
        std::wstring path = StreamPathW(streamName);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return 0;
        LARGE_INTEGER li{};
        if (!GetFileSizeEx(h, &li)) { CloseHandle(h); return 0; }
        CloseHandle(h);
        return static_cast<ULONGLONG>(li.QuadPart);
    }

    bool DeleteStream(const std::string& streamName) {
        std::wstring path = StreamPathW(streamName);
        return DeleteFileW(path.c_str()) ? true : false;
    }

    bool StreamExists(const std::string& streamName) {
        std::wstring path = StreamPathW(streamName);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        CloseHandle(h);
        return true;
    }

    struct StreamInfo { std::string name; ULONGLONG size; };

    std::vector<StreamInfo> ListStreams() {
        std::vector<StreamInfo> result;
        WIN32_FIND_STREAM_DATA findData;
        HANDLE hFind = FindFirstStreamW(baseFileW.c_str(), FindStreamInfoStandard, &findData, 0);
        if (hFind == INVALID_HANDLE_VALUE) return result;

        do {
            std::wstring s(findData.cStreamName); // format ":name:$DATA" or "::$DATA"
            if (s.size() > 3) {
                size_t first = s.find(L':');
                size_t second = s.find(L':', first + 1);
                if (first != std::wstring::npos && second != std::wstring::npos && second > first + 1) {
                    std::wstring nameW = s.substr(first + 1, second - (first + 1));
                    if (!nameW.empty()) {
                        StreamInfo info;
                        info.name = WToUtf8(nameW);
                        info.size = static_cast<ULONGLONG>(findData.StreamSize.QuadPart);
                        result.push_back(info);
                    }
                }
            }
        } while (FindNextStreamW(hFind, &findData));
        FindClose(hFind);
        return result;
    }
};

static void ShowMenu() {
    std::cout << "\n=== NTFS Streams Manager ===\n"
              << "1. Create new stream\n"
              << "2. Write to stream\n"
              << "3. Read from stream\n"
              << "4. Append to stream\n"
              << "5. Get stream size\n"
              << "6. Check if stream exists\n"
              << "7. Delete stream\n"
              << "8. List streams\n"
              << "9. Exit\n"
              << "Choose option: ";
}

int main() {
    std::string fileName;
    std::cout << "Enter base file path: ";
    std::getline(std::cin, fileName);

    std::wstring fileW = Utf8ToW(fileName);
    HANDLE hFile = CreateFileW(fileW.c_str(), GENERIC_WRITE, 0, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        std::cout << "Cannot create/open base file! Error: " << GetLastError() << "\n";
        return 1;
    }

    DWORD err = GetLastError();
    if (err == ERROR_ALREADY_EXISTS)
        std::cout << "Using " << fileName << " as base file\n";
    else
        std::cout << "Created new file in path " << fileName << "\n";

    CloseHandle(hFile);

    NTFSStreamManager sm(fileName);
    for (;;) {
        ShowMenu();
        std::string line;
        if (!std::getline(std::cin, line)) break;
        int choice = -1;
        try { choice = std::stoi(line); } catch (...) {
            std::cout << "Invalid input. Enter a number from the menu.\n"; continue;
        }

        if (choice == 9) { std::cout << "Goodbye!\n"; break; }

        std::string streamName, data;
        switch (choice) {
            case 1:
                std::cout << "Enter new stream name: ";
                std::getline(std::cin, streamName);
                sm.CreateStream(streamName);
                break;
            case 2:
                std::cout << "Enter stream name: ";
                std::getline(std::cin, streamName);
                std::cout << "Enter data to write: ";
                std::getline(std::cin, data);
                sm.WriteToStream(streamName, data);
                break;
            case 3: {
                std::cout << "Enter stream name: ";
                std::getline(std::cin, streamName);
                std::string content = sm.ReadFromStream(streamName);
                if (content.empty()) std::cout << "Stream is empty or doesn't exist\n";
                else std::cout << "Stream content: " << content << "\n";
                break;
            }
            case 4:
                std::cout << "Enter stream name: ";
                std::getline(std::cin, streamName);
                std::cout << "Enter data to append: ";
                std::getline(std::cin, data);
                std::cout << (sm.AppendToStream(streamName, data) ? "Data appended successfully\n" : "Error appending data\n");
                break;
            case 5:
                std::cout << "Enter stream name: ";
                std::getline(std::cin, streamName);
                std::cout << "Stream size: " << sm.GetStreamSize(streamName) << " bytes\n";
                break;
            case 6:
                std::cout << "Enter stream name: ";
                std::getline(std::cin, streamName);
                std::cout << (sm.StreamExists(streamName) ? "Stream exists\n" : "Stream does not exist\n");
                break;
            case 7:
                std::cout << "Enter stream name: ";
                std::getline(std::cin, streamName);
                std::cout << (sm.DeleteStream(streamName) ? "Stream deleted successfully\n" : "Error deleting stream\n");
                break;
            case 8: {
                auto list = sm.ListStreams();
                if (list.empty()) {
                    std::cout << "No named streams found (or not supported).\n";
                } else {
                    std::cout << "Streams:\n";
                    for (auto& s : list)
                        std::cout << " - " << s.name << " (" << s.size << " bytes)\n";
                }
                break;
            }
            default:
                std::cout << "Invalid choice. Pick a number from the menu.\n";
                break;
        }
    }
    return 0;
}

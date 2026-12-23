export module loia.internal.win32;

#if defined(_WIN32)

// Private x64 Windows ABI. This module also serves loia.core, so it cannot import it.
// Keep opaque types incomplete when only pointers cross the API boundary.
export namespace loia::win32 {

using BOOL = int;
using BOOLEAN = unsigned char;
using WORD = unsigned short;
using DWORD = unsigned long;
using LONG = long;
using ULONG = unsigned long;
using ULONG_PTR = __SIZE_TYPE__;
using LONGLONG = long long;
using HANDLE = void *;
using HMODULE = struct HINSTANCE__ *;
using LPCWSTR = const wchar_t *;
using LPWSTR = wchar_t *;
using PUCHAR = unsigned char *;
using FARPROC = __INTPTR_TYPE__(__stdcall *)();
using BCryptGenRandomFn = LONG(__stdcall *)(void *, PUCHAR, ULONG, ULONG);
using RtlGenRandomFn = BOOLEAN(__stdcall *)(void *, ULONG);

static_assert(sizeof(BOOL) == 4 && sizeof(BOOLEAN) == 1 && sizeof(wchar_t) == 2 && sizeof(WORD) == 2);
static_assert(sizeof(DWORD) == 4 && sizeof(LONG) == 4 && sizeof(ULONG_PTR) == 8 && sizeof(HANDLE) == 8);

union LARGE_INTEGER {
    LONGLONG QuadPart;
};

union ULARGE_INTEGER {
    unsigned long long QuadPart;
};

struct FILETIME {
    DWORD dwLowDateTime, dwHighDateTime;
};

struct SRWLOCK {
    void *Ptr;
};

struct CONDITION_VARIABLE {
    void *Ptr;
};

struct SYSTEM_INFO {
    DWORD dwOemId;
    DWORD dwPageSize;
    void *lpMinimumApplicationAddress, *lpMaximumApplicationAddress;
    ULONG_PTR dwActiveProcessorMask;
    DWORD dwNumberOfProcessors, dwProcessorType, dwAllocationGranularity;
    WORD wProcessorLevel, wProcessorRevision;
};

struct SECURITY_ATTRIBUTES {
    DWORD nLength;
    void *lpSecurityDescriptor;
    BOOL bInheritHandle;
};

struct STARTUPINFOW {
    DWORD cb;
    LPWSTR lpReserved, lpDesktop, lpTitle;
    DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
    WORD wShowWindow, cbReserved2;
    PUCHAR lpReserved2;
    HANDLE hStdInput, hStdOutput, hStdError;
};

struct PROCESS_INFORMATION {
    HANDLE hProcess, hThread;
    DWORD dwProcessId, dwThreadId;
};

struct EXCEPTION_POINTERS;
using LPTOP_LEVEL_EXCEPTION_FILTER = LONG(__stdcall *)(EXCEPTION_POINTERS *);

struct OVERLAPPED;

struct BY_HANDLE_FILE_INFORMATION {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD dwVolumeSerialNumber, nFileSizeHigh, nFileSizeLow, nNumberOfLinks, nFileIndexHigh, nFileIndexLow;
};

struct WIN32_FILE_ATTRIBUTE_DATA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow;
};

inline constexpr int MAX_PATH = 260;

struct WIN32_FIND_DATAW {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
    wchar_t cFileName[MAX_PATH], cAlternateFileName[14];
};

struct FILE_BASIC_INFO {
    LARGE_INTEGER CreationTime, LastAccessTime, LastWriteTime, ChangeTime;
    DWORD FileAttributes;
};

struct FILE_DISPOSITION_INFO {
    BOOLEAN DeleteFile;
};

struct FILE_RENAME_INFO {
    union {
        BOOLEAN ReplaceIfExists;
        DWORD Flags;
    };

    HANDLE RootDirectory;
    DWORD FileNameLength;
    wchar_t FileName[1];
};

static_assert(sizeof(LARGE_INTEGER) == 8 && alignof(LARGE_INTEGER) == 8);
static_assert(sizeof(ULARGE_INTEGER) == 8 && alignof(ULARGE_INTEGER) == 8);
static_assert(sizeof(FILETIME) == 8 && alignof(FILETIME) == 4);
static_assert(sizeof(SRWLOCK) == 8 && alignof(SRWLOCK) == 8);
static_assert(sizeof(CONDITION_VARIABLE) == 8 && alignof(CONDITION_VARIABLE) == 8);
static_assert(sizeof(SYSTEM_INFO) == 48 && alignof(SYSTEM_INFO) == 8);
static_assert(__builtin_offsetof(SYSTEM_INFO, dwNumberOfProcessors) == 32);
static_assert(sizeof(SECURITY_ATTRIBUTES) == 24 && alignof(SECURITY_ATTRIBUTES) == 8);
static_assert(__builtin_offsetof(SECURITY_ATTRIBUTES, bInheritHandle) == 16);
static_assert(sizeof(STARTUPINFOW) == 104 && alignof(STARTUPINFOW) == 8);
static_assert(__builtin_offsetof(STARTUPINFOW, dwFlags) == 60 && __builtin_offsetof(STARTUPINFOW, hStdInput) == 80);
static_assert(sizeof(PROCESS_INFORMATION) == 24 && alignof(PROCESS_INFORMATION) == 8);
static_assert(sizeof(BY_HANDLE_FILE_INFORMATION) == 52 && alignof(BY_HANDLE_FILE_INFORMATION) == 4);
static_assert(__builtin_offsetof(BY_HANDLE_FILE_INFORMATION, nFileIndexHigh) == 44);
static_assert(sizeof(WIN32_FILE_ATTRIBUTE_DATA) == 36 && alignof(WIN32_FILE_ATTRIBUTE_DATA) == 4);
static_assert(sizeof(WIN32_FIND_DATAW) == 592 && alignof(WIN32_FIND_DATAW) == 4);
static_assert(__builtin_offsetof(WIN32_FIND_DATAW, cFileName) == 44);
static_assert(sizeof(FILE_BASIC_INFO) == 40 && alignof(FILE_BASIC_INFO) == 8);
static_assert(sizeof(FILE_DISPOSITION_INFO) == 1 && alignof(FILE_DISPOSITION_INFO) == 1);
static_assert(sizeof(FILE_RENAME_INFO) == 24 && alignof(FILE_RENAME_INFO) == 8);
static_assert(__builtin_offsetof(FILE_RENAME_INFO, RootDirectory) == 8 && __builtin_offsetof(FILE_RENAME_INFO, FileName) == 20);

enum FILE_INFO_BY_HANDLE_CLASS : int { FileBasicInfo = 0, FileRenameInfo = 3, FileDispositionInfo = 4 };

enum FINDEX_INFO_LEVELS : int { FindExInfoBasic = 1 };

enum FINDEX_SEARCH_OPS : int { FindExSearchNameMatch = 0 };

enum GET_FILEEX_INFO_LEVELS : int { GetFileExInfoStandard = 0 };

inline constexpr BOOL FALSE = 0, TRUE = 1;
inline constexpr DWORD INFINITE = 0xffffffff;
inline constexpr WORD ALL_PROCESSOR_GROUPS = 0xffff;
inline constexpr DWORD STD_INPUT_HANDLE = static_cast<DWORD>(-10);
inline constexpr DWORD STD_OUTPUT_HANDLE = static_cast<DWORD>(-11);
inline constexpr DWORD STD_ERROR_HANDLE = static_cast<DWORD>(-12);
inline constexpr DWORD ENABLE_VIRTUAL_TERMINAL_PROCESSING = 4;
inline constexpr DWORD HANDLE_FLAG_INHERIT = 1;
inline constexpr DWORD STARTF_USESTDHANDLES = 0x100;
inline constexpr DWORD LOAD_LIBRARY_SEARCH_SYSTEM32 = 0x800;
inline constexpr LONG EXCEPTION_CONTINUE_SEARCH = 0;
inline constexpr unsigned SEM_FAILCRITICALERRORS = 1, SEM_NOGPFAULTERRORBOX = 2, SEM_NOOPENFILEERRORBOX = 0x8000;
inline constexpr unsigned CP_UTF8 = 65001;
inline constexpr DWORD MB_ERR_INVALID_CHARS = 8, WC_ERR_INVALID_CHARS = 0x80;
inline constexpr DWORD FORMAT_MESSAGE_ALLOCATE_BUFFER = 0x100, FORMAT_MESSAGE_IGNORE_INSERTS = 0x200, FORMAT_MESSAGE_FROM_SYSTEM = 0x1000;
inline constexpr DWORD LANG_ENGLISH_US = 0x0409, LANG_NEUTRAL_DEFAULT = 0x0400;

// The all-ones pointer cannot be a C++ constant expression.
inline HANDLE const INVALID_HANDLE_VALUE = reinterpret_cast<HANDLE>(~ULONG_PTR{0});
inline constexpr DWORD INVALID_FILE_ATTRIBUTES = 0xffffffff;
inline constexpr DWORD GENERIC_READ = 0x80000000, GENERIC_WRITE = 0x40000000, DELETE = 0x10000;
inline constexpr DWORD FILE_GENERIC_WRITE = 0x120116, FILE_WRITE_DATA = 2, FILE_LIST_DIRECTORY = 1, FILE_READ_ATTRIBUTES = 0x80;
inline constexpr DWORD FILE_SHARE_READ = 1, FILE_SHARE_WRITE = 2, FILE_SHARE_DELETE = 4;
inline constexpr DWORD CREATE_NEW = 1, CREATE_ALWAYS = 2, OPEN_EXISTING = 3, OPEN_ALWAYS = 4;
inline constexpr DWORD FILE_ATTRIBUTE_READONLY = 1, FILE_ATTRIBUTE_DIRECTORY = 0x10, FILE_ATTRIBUTE_NORMAL = 0x80;
inline constexpr DWORD FILE_ATTRIBUTE_REPARSE_POINT = 0x400;
inline constexpr DWORD FILE_FLAG_BACKUP_SEMANTICS = 0x02000000, FILE_FLAG_OPEN_REPARSE_POINT = 0x00200000;
inline constexpr DWORD FILE_BEGIN = 0, FILE_CURRENT = 1;
inline constexpr DWORD FILE_NAME_NORMALIZED = 0, VOLUME_NAME_DOS = 0;
inline constexpr DWORD MOVEFILE_REPLACE_EXISTING = 1;
inline constexpr DWORD SYMBOLIC_LINK_FLAG_DIRECTORY = 1, SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE = 2;
inline constexpr DWORD IO_REPARSE_TAG_MOUNT_POINT = 0xa0000003, IO_REPARSE_TAG_SYMLINK = 0xa000000c;
inline constexpr DWORD MAXIMUM_REPARSE_DATA_BUFFER_SIZE = 16 * 1024;
inline constexpr DWORD FSCTL_GET_REPARSE_POINT = 0x900a8;

inline constexpr DWORD ERROR_SUCCESS = 0;
inline constexpr DWORD ERROR_FILE_NOT_FOUND = 2;
inline constexpr DWORD ERROR_PATH_NOT_FOUND = 3;
inline constexpr DWORD ERROR_TOO_MANY_OPEN_FILES = 4;
inline constexpr DWORD ERROR_ACCESS_DENIED = 5;
inline constexpr DWORD ERROR_INVALID_HANDLE = 6;
inline constexpr DWORD ERROR_NOT_ENOUGH_MEMORY = 8;
inline constexpr DWORD ERROR_OUTOFMEMORY = 14;
inline constexpr DWORD ERROR_INVALID_DRIVE = 15;
inline constexpr DWORD ERROR_NOT_SAME_DEVICE = 17;
inline constexpr DWORD ERROR_NO_MORE_FILES = 18;
inline constexpr DWORD ERROR_WRITE_PROTECT = 19;
inline constexpr DWORD ERROR_CRC = 23;
inline constexpr DWORD ERROR_WRITE_FAULT = 29;
inline constexpr DWORD ERROR_READ_FAULT = 30;
inline constexpr DWORD ERROR_SHARING_VIOLATION = 32;
inline constexpr DWORD ERROR_LOCK_VIOLATION = 33;
inline constexpr DWORD ERROR_HANDLE_EOF = 38;
inline constexpr DWORD ERROR_HANDLE_DISK_FULL = 39;
inline constexpr DWORD ERROR_NOT_SUPPORTED = 50;
inline constexpr DWORD ERROR_BAD_NETPATH = 53;
inline constexpr DWORD ERROR_BAD_NET_NAME = 67;
inline constexpr DWORD ERROR_FILE_EXISTS = 80;
inline constexpr DWORD ERROR_INVALID_PARAMETER = 87;
inline constexpr DWORD ERROR_BROKEN_PIPE = 109;
inline constexpr DWORD ERROR_DISK_FULL = 112;
inline constexpr DWORD ERROR_CALL_NOT_IMPLEMENTED = 120;
inline constexpr DWORD ERROR_SEM_TIMEOUT = 121;
inline constexpr DWORD ERROR_INVALID_NAME = 123;
inline constexpr DWORD ERROR_DIR_NOT_EMPTY = 145;
inline constexpr DWORD ERROR_BAD_PATHNAME = 161;
inline constexpr DWORD ERROR_BUSY = 170;
inline constexpr DWORD ERROR_ALREADY_EXISTS = 183;
inline constexpr DWORD ERROR_ENVVAR_NOT_FOUND = 203;
inline constexpr DWORD ERROR_FILENAME_EXCED_RANGE = 206;
inline constexpr DWORD ERROR_FILE_TOO_LARGE = 223;
inline constexpr DWORD ERROR_NO_DATA = 232;
inline constexpr DWORD ERROR_PIPE_NOT_CONNECTED = 233;
inline constexpr DWORD WAIT_TIMEOUT = 258;
inline constexpr DWORD ERROR_DIRECTORY = 267;
inline constexpr DWORD ERROR_OPERATION_ABORTED = 995;
inline constexpr DWORD ERROR_NO_UNICODE_TRANSLATION = 1113;
inline constexpr DWORD ERROR_IO_DEVICE = 1117;
inline constexpr DWORD ERROR_PRIVILEGE_NOT_HELD = 1314;
inline constexpr DWORD ERROR_TIMEOUT = 1460;
inline constexpr DWORD ERROR_CANT_RESOLVE_FILENAME = 1921;

extern "C" {
__declspec(dllimport) BOOL __stdcall QueryPerformanceFrequency(LARGE_INTEGER *);
__declspec(dllimport) BOOL __stdcall QueryPerformanceCounter(LARGE_INTEGER *);
__declspec(dllimport) void __stdcall GetSystemTimePreciseAsFileTime(FILETIME *);
__declspec(dllimport) void __stdcall GetSystemInfo(SYSTEM_INFO *);
__declspec(dllimport) DWORD __stdcall GetActiveProcessorCount(WORD);
__declspec(dllimport) DWORD __stdcall GetCurrentThreadId();
__declspec(dllimport) DWORD __stdcall GetCurrentProcessId();
__declspec(dllimport) void __stdcall Sleep(DWORD);
__declspec(dllimport) BOOL __stdcall SwitchToThread();
__declspec(dllimport) DWORD __stdcall WaitForSingleObject(HANDLE, DWORD);

__declspec(dllimport) void __stdcall AcquireSRWLockExclusive(SRWLOCK *);
__declspec(dllimport) BOOLEAN __stdcall TryAcquireSRWLockExclusive(SRWLOCK *);
__declspec(dllimport) void __stdcall ReleaseSRWLockExclusive(SRWLOCK *);
__declspec(dllimport) void __stdcall InitializeConditionVariable(CONDITION_VARIABLE *);
__declspec(dllimport) BOOL __stdcall SleepConditionVariableSRW(CONDITION_VARIABLE *, SRWLOCK *, DWORD, ULONG);
__declspec(dllimport) void __stdcall WakeConditionVariable(CONDITION_VARIABLE *);
__declspec(dllimport) void __stdcall WakeAllConditionVariable(CONDITION_VARIABLE *);

__declspec(dllimport) HMODULE __stdcall LoadLibraryExW(LPCWSTR, HANDLE, DWORD);
__declspec(dllimport) FARPROC __stdcall GetProcAddress(HMODULE, const char *);
__declspec(dllimport) BOOL __stdcall FreeLibrary(HMODULE);
__declspec(dllimport) DWORD __stdcall GetModuleFileNameW(HMODULE, LPWSTR, DWORD);
__declspec(dllimport) DWORD __stdcall GetEnvironmentVariableW(LPCWSTR, LPWSTR, DWORD);
__declspec(dllimport) BOOL __stdcall SetEnvironmentVariableW(LPCWSTR, LPCWSTR);
__declspec(dllimport) int __stdcall MultiByteToWideChar(unsigned, DWORD, const char *, int, LPWSTR, int);
__declspec(dllimport) int __stdcall WideCharToMultiByte(unsigned, DWORD, LPCWSTR, int, char *, int, const char *, BOOL *);
__declspec(dllimport) DWORD __stdcall GetLastError();
__declspec(dllimport) void __stdcall SetLastError(DWORD);
__declspec(dllimport) DWORD __stdcall FormatMessageW(DWORD, const void *, DWORD, DWORD, LPWSTR, DWORD, __builtin_va_list *);
__declspec(dllimport) HANDLE __stdcall LocalFree(HANDLE);

__declspec(dllimport) LPTOP_LEVEL_EXCEPTION_FILTER __stdcall SetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER);
__declspec(dllimport) unsigned __stdcall SetErrorMode(unsigned);
__declspec(dllimport) LPWSTR __stdcall GetCommandLineW();
__declspec(dllimport) BOOL __stdcall CreateProcessW(LPCWSTR, LPWSTR, SECURITY_ATTRIBUTES *, SECURITY_ATTRIBUTES *, BOOL, DWORD, void *,
                                                    LPCWSTR, STARTUPINFOW *, PROCESS_INFORMATION *);
__declspec(dllimport) BOOL __stdcall GetExitCodeProcess(HANDLE, DWORD *);
__declspec(dllimport) BOOL __stdcall CreatePipe(HANDLE *, HANDLE *, SECURITY_ATTRIBUTES *, DWORD);
__declspec(dllimport) BOOL __stdcall SetHandleInformation(HANDLE, DWORD, DWORD);
__declspec(dllimport) HANDLE __stdcall GetStdHandle(DWORD);
__declspec(dllimport) BOOL __stdcall SetStdHandle(DWORD, HANDLE);
__declspec(dllimport) BOOL __stdcall GetConsoleMode(HANDLE, DWORD *);
__declspec(dllimport) BOOL __stdcall SetConsoleMode(HANDLE, DWORD);
__declspec(dllimport) BOOL __stdcall CloseHandle(HANDLE);

__declspec(dllimport) HANDLE __stdcall CreateFileW(LPCWSTR, DWORD, DWORD, SECURITY_ATTRIBUTES *, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL __stdcall ReadFile(HANDLE, void *, DWORD, DWORD *, OVERLAPPED *);
__declspec(dllimport) BOOL __stdcall WriteFile(HANDLE, const void *, DWORD, DWORD *, OVERLAPPED *);
__declspec(dllimport) BOOL __stdcall FlushFileBuffers(HANDLE);
__declspec(dllimport) BOOL __stdcall SetEndOfFile(HANDLE);
__declspec(dllimport) BOOL __stdcall SetFilePointerEx(HANDLE, LARGE_INTEGER, LARGE_INTEGER *, DWORD);
__declspec(dllimport) BOOL __stdcall GetFileSizeEx(HANDLE, LARGE_INTEGER *);
__declspec(dllimport) BOOL __stdcall GetFileInformationByHandle(HANDLE, BY_HANDLE_FILE_INFORMATION *);
__declspec(dllimport) BOOL __stdcall GetFileInformationByHandleEx(HANDLE, FILE_INFO_BY_HANDLE_CLASS, void *, DWORD);
__declspec(dllimport) BOOL __stdcall SetFileInformationByHandle(HANDLE, FILE_INFO_BY_HANDLE_CLASS, void *, DWORD);
__declspec(dllimport) DWORD __stdcall GetFileAttributesW(LPCWSTR);
__declspec(dllimport) BOOL __stdcall GetFileAttributesExW(LPCWSTR, GET_FILEEX_INFO_LEVELS, void *);
__declspec(dllimport) BOOL __stdcall SetFileAttributesW(LPCWSTR, DWORD);
__declspec(dllimport) BOOL __stdcall DeviceIoControl(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, OVERLAPPED *);
__declspec(dllimport) HANDLE __stdcall FindFirstFileExW(LPCWSTR, FINDEX_INFO_LEVELS, void *, FINDEX_SEARCH_OPS, void *, DWORD);
__declspec(dllimport) BOOL __stdcall FindNextFileW(HANDLE, WIN32_FIND_DATAW *);
__declspec(dllimport) BOOL __stdcall FindClose(HANDLE);
__declspec(dllimport) DWORD __stdcall GetFullPathNameW(LPCWSTR, DWORD, LPWSTR, LPWSTR *);
__declspec(dllimport) DWORD __stdcall GetFinalPathNameByHandleW(HANDLE, LPWSTR, DWORD, DWORD);
__declspec(dllimport) DWORD __stdcall GetCurrentDirectoryW(DWORD, LPWSTR);
__declspec(dllimport) DWORD __stdcall GetTempPathW(DWORD, LPWSTR);
__declspec(dllimport) BOOL __stdcall GetDiskFreeSpaceExW(LPCWSTR, ULARGE_INTEGER *, ULARGE_INTEGER *, ULARGE_INTEGER *);
__declspec(dllimport) BOOL __stdcall CreateDirectoryW(LPCWSTR, SECURITY_ATTRIBUTES *);
__declspec(dllimport) BOOL __stdcall RemoveDirectoryW(LPCWSTR);
__declspec(dllimport) BOOL __stdcall DeleteFileW(LPCWSTR);
__declspec(dllimport) BOOL __stdcall MoveFileExW(LPCWSTR, LPCWSTR, DWORD);
__declspec(dllimport) BOOL __stdcall CopyFileW(LPCWSTR, LPCWSTR, BOOL);
__declspec(dllimport) BOOLEAN __stdcall CreateSymbolicLinkW(LPCWSTR, LPCWSTR, DWORD);
}

} // namespace loia::win32

#endif

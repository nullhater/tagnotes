#include "NotesStore.h"
#include "WindowsText.h"

#include <windows.h>
#include <shlobj.h>

#include <tagnotes_api.h>

#include <algorithm>
#include <string_view>
#include <utility>

namespace tagnotes {
namespace {

NotesError windowsFailure(Translation message, DWORD code) {
    const auto& localize = windowsText();
    return {std::wstring(localize(message)) + L" " + localize(strings::windowsErrorCode) + L" " + std::to_wstring(code)};
}

std::string toUtf8(std::wstring_view text) {
    if (text.empty()) return {};
    const int size = static_cast<int>(text.size());
    const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size, nullptr, 0, nullptr, nullptr);
    if (length == 0) throw NotesError{windowsText()(strings::encodeFailed)};
    std::string bytes(length, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size, bytes.data(), length, nullptr, nullptr);
    return bytes;
}

std::wstring fromUtf8(std::string_view text) {
    if (text.empty()) return {};
    const int size = static_cast<int>(text.size());
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
    if (length == 0) throw NotesError{windowsText()(strings::decodeFailed)};
    std::wstring wide(length, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, wide.data(), length);
    return wide;
}

HMODULE loadCore() {
    // Keep the Kotlin runtime and its worker threads loaded for the life of the process.
    static const HMODULE library = [] {
        const HMODULE handle = LoadLibraryExW(L"tagnotes.dll", nullptr,
                                               LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!handle) {
            throw windowsFailure(strings::libraryLoadFailed, GetLastError());
        }
        return handle;
    }();
    return library;
}

struct DirectoryLock {
    HANDLE handle;

    explicit DirectoryLock(const std::filesystem::path& directory) {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (error) throw NotesError{std::wstring(windowsText()(strings::createFolderFailed)) + L" " + directory.wstring()};

        handle = CreateFileW((directory / L".lock").c_str(), GENERIC_READ, 0, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            const DWORD code = GetLastError();
            if (code == ERROR_SHARING_VIOLATION) throw NotesError{windowsText()(strings::folderInUse)};
            throw windowsFailure(strings::openFolderFailed, code);
        }
    }

    ~DirectoryLock() { CloseHandle(handle); }
};

template<class Ref>
struct KotlinRef {
    tagnotes_ExportedSymbols& symbols;
    Ref value;

    KotlinRef(tagnotes_ExportedSymbols& symbols, Ref value) : symbols(symbols), value(value) {}
    KotlinRef(KotlinRef&& other) noexcept : symbols(other.symbols), value(std::exchange(other.value, Ref{})) {}
    KotlinRef(const KotlinRef&) = delete;
    KotlinRef& operator=(const KotlinRef&) = delete;
    ~KotlinRef() { if (value.pinned) symbols.DisposeStablePointer(value.pinned); }
};

struct KotlinString {
    tagnotes_ExportedSymbols& symbols;
    const char* value;

    ~KotlinString() { if (value) symbols.DisposeString(value); }
    std::wstring wide() const { return value ? fromUtf8(value) : std::wstring{}; }
};

tagnotes_ExportedSymbols& exportedSymbols(HMODULE library) {
    const auto entry = GetProcAddress(library, "tagnotes_symbols");
    if (!entry) throw NotesError{windowsText()(strings::incompatibleLibrary)};
    // GetProcAddress returns an untyped function pointer. Recover its generated signature.
    return *reinterpret_cast<decltype(&tagnotes_symbols)>(entry)();
}

} // namespace

struct NotesStore::Impl {
    DirectoryLock lock;
    tagnotes_ExportedSymbols& symbols;
    decltype(symbols.kotlin.root.io.github.nullhater.tagnotes.windows)& api;
    KotlinRef<tagnotes_kref_io_github_nullhater_tagnotes_windows_WindowsNotes> store;

    explicit Impl(const std::filesystem::path& directory)
        : lock(directory), symbols(exportedSymbols(loadCore())),
          api(symbols.kotlin.root.io.github.nullhater.tagnotes.windows),
          store(symbols, api.WindowsNotes.WindowsNotes(toUtf8(directory.wstring()).c_str())) {}

    auto makeTags(const Tags& tags) const {
        KotlinRef reference{symbols, api.WindowsTags.WindowsTags()};
        for (const auto& tag : tags) api.WindowsTags.add(reference.value, toUtf8(tag).c_str());
        return reference;
    }

    void check(tagnotes_kref_io_github_nullhater_tagnotes_windows_WindowsNotesResult result) const {
        const KotlinString error{symbols, api.WindowsNotesResult.get_error(result)};
        if (error.value) throw NotesError{error.wide()};
    }

    Tags readTags(tagnotes_kref_io_github_nullhater_tagnotes_windows_WindowsNotesResult result) const {
        Tags tags;
        const int count = api.WindowsNotesResult.get_tagCount(result);
        tags.reserve(count);
        for (int index = 0; index < count; ++index) {
            tags.push_back(KotlinString{symbols, api.WindowsNotesResult.tag(result, index)}.wide());
        }
        return tags;
    }

    Note readNote(tagnotes_kref_io_github_nullhater_tagnotes_windows_WindowsNotesResult result, int index) const {
        const KotlinRef note{symbols, api.WindowsNotesResult.note(result, index)};
        Note value;
        value.id = KotlinString{symbols, api.WindowsNote.get_id(note.value)}.wide();
        value.text = KotlinString{symbols, api.WindowsNote.get_text(note.value)}.wide();
        const int count = api.WindowsNote.get_tagCount(note.value);
        value.tags.reserve(count);
        for (int tag = 0; tag < count; ++tag) {
            value.tags.push_back(KotlinString{symbols, api.WindowsNote.tag(note.value, tag)}.wide());
        }
        std::sort(value.tags.begin(), value.tags.end());
        return value;
    }
};

std::filesystem::path userDataDirectory() {
    PWSTR folder = nullptr;
    const HRESULT result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(folder, CoTaskMemFree);
    if (FAILED(result)) throw NotesError{windowsText()(strings::localDataNotFound)};
    return std::filesystem::path(path.get()) / L"Tagnotes";
}

NotesStore::NotesStore(const std::filesystem::path& directory) : impl(std::make_unique<Impl>(directory)) {}
NotesStore::~NotesStore() = default;

Snapshot NotesStore::load(const Tags& filters) const {
    const auto tags = impl->makeTags(filters);
    const KotlinRef result{impl->symbols, impl->api.WindowsNotes.load(impl->store.value, tags.value)};
    impl->check(result.value);
    Snapshot snapshot;
    const int count = impl->api.WindowsNotesResult.get_noteCount(result.value);
    snapshot.notes.reserve(count);
    for (int index = 0; index < count; ++index) snapshot.notes.push_back(impl->readNote(result.value, index));
    snapshot.tags = impl->readTags(result.value);
    return snapshot;
}

SaveResult NotesStore::save(const std::wstring& id, const std::wstring& text, const Tags& tags) const {
    const std::string utf8Id = toUtf8(id);
    const std::string utf8Text = toUtf8(text);
    const auto inputTags = impl->makeTags(tags);
    const KotlinRef result{impl->symbols, impl->api.WindowsNotes.save(
        impl->store.value, id.empty() ? nullptr : utf8Id.c_str(), utf8Text.c_str(), inputTags.value)};
    impl->check(result.value);
    return {impl->readNote(result.value, 0), impl->readTags(result.value)};
}

Tags NotesStore::remove(const std::wstring& id) const {
    const KotlinRef result{impl->symbols, impl->api.WindowsNotes.delete_(impl->store.value, toUtf8(id).c_str())};
    impl->check(result.value);
    return impl->readTags(result.value);
}

} // namespace tagnotes

#include "NotesStore.h"
#include "WindowsText.h"

#include <windows.h>

#include <iostream>
#include <stdexcept>

namespace {

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void exerciseLocalization() {
    const tagnotes::WindowsText english(MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US));
    const tagnotes::WindowsText russian(MAKELANGID(LANG_RUSSIAN, SUBLANG_DEFAULT));
    const tagnotes::WindowsText fallback(MAKELANGID(LANG_GERMAN, SUBLANG_DEFAULT));
    check(std::wstring_view(english(tagnotes::strings::newNote)) == L"New note", "English display language");
    check(std::wstring_view(russian(tagnotes::strings::newNote)) == L"Новая заметка", "Russian display language");
    check(std::wstring_view(fallback(tagnotes::strings::newNote)) == L"New note", "unsupported language falls back to English");
    check(fallback.dialogLanguage() == english.dialogLanguage(), "native dialog uses the fallback language");
    check(english.noteCount(0) == L"0 notes" && english.noteCount(1) == L"1 note", "English singular and plural");
    check(russian.noteCount(1) == L"1 заметка" && russian.noteCount(2) == L"2 заметки" &&
          russian.noteCount(11) == L"11 заметок" && russian.noteCount(21) == L"21 заметка" &&
          russian.noteCount(24) == L"24 заметки", "Russian note count forms");
    check(english.deletionMessage(L"{Ideas}") == L"“{Ideas}” will be deleted.", "format preserves literal note title");
    check(russian.deletionMessage(L"Планы") == L"«Планы» будет удалена.", "Russian deletion message");
}

struct TestDirectory {
    const std::filesystem::path path = std::filesystem::current_path() /
        (L"Заметки-🗒-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));

    ~TestDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

void exerciseStore(const std::filesystem::path& directory) {
    const std::wstring sharedText = L"Заметка 🗒\r\nПервая строка\nВторая строка";
    std::wstring sharedId;
    {
        const tagnotes::NotesStore store(directory);
        check(store.load({}).notes.empty(), "new store is empty");
        try {
            const tagnotes::NotesStore second(directory);
            throw std::runtime_error("opened a second writer to the same directory");
        } catch (const tagnotes::NotesError&) {
        }

        sharedId = store.save({}, sharedText, {L"работа", L"личное"}).note.id;
        store.save({}, L"Ещё одна", {L"личное"});
        store.save({}, L"Без тегов", {});
        check(!sharedId.empty(), "create returns an ID");
        check(store.load({}).notes.size() == 3, "untagged notes are listed");
        const auto filtered = store.load({L"работа", L"личное"});
        check(filtered.notes.size() == 2, "OR filter includes both matches and deduplicates a shared note");
        const auto result = store.save(sharedId, sharedText + L"!", {L"работа"});
        check(result.note.id == sharedId, "edit keeps note ID");
        check(store.load({L"личное"}).notes.size() == 1, "edit updates tag index");
        try {
            store.save(L"00000000-0000-0000-0000-000000000000", L"Нет такой заметки", {});
            throw std::runtime_error("missing edit unexpectedly succeeded");
        } catch (const tagnotes::NotesError&) {
        }
    }
    {
        const tagnotes::NotesStore reopened(directory);
        const auto snapshot = reopened.load({L"работа"});
        check(snapshot.notes.size() == 1, "filter works after reopen");
        check(snapshot.notes.front().text == sharedText + L"!", "Unicode and mixed line endings survive reopen");
        check(snapshot.notes.front().tags == tagnotes::Tags{L"работа"}, "changed tags survive reopen");
        check(reopened.remove(sharedId) == tagnotes::Tags{L"личное"}, "deleting the last match drops its tag");
    }
    const tagnotes::NotesStore reopened(directory);
    check(reopened.load({}).notes.size() == 2, "deletion survives reopen");
}

} // namespace

int main() {
    try {
        exerciseLocalization();
        const TestDirectory directory;
        exerciseStore(directory.path);
        return 0;
    } catch (const tagnotes::NotesError& error) {
        std::wcerr << error.message << L'\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}

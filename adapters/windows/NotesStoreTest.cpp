#include "NotesStore.h"

#include <windows.h>

#include <iostream>
#include <stdexcept>

namespace {

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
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

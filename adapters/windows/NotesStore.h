#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace tagnotes {

using Tags = std::vector<std::wstring>;

struct Note {
    std::wstring id;
    std::wstring text;
    Tags tags;
};

struct Snapshot {
    std::vector<Note> notes;
    Tags tags;
};

struct SaveResult {
    Note note;
    Tags tags;
};

struct NotesError {
    std::wstring message;
};

std::filesystem::path userDataDirectory();

class NotesStore {
public:
    explicit NotesStore(const std::filesystem::path& directory);
    ~NotesStore();

    Snapshot load(const Tags& filters) const;
    SaveResult save(const std::wstring& id, const std::wstring& text, const Tags& tags) const;
    Tags remove(const std::wstring& id) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace tagnotes

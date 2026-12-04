#pragma once

#include <windows.h>

#include <string>
#include <string_view>

namespace tagnotes {

enum class UiLanguage { english, russian };

struct Translation {
    constexpr Translation(const wchar_t* english, const wchar_t* russian) : english(english), russian(russian) {}

    const wchar_t* english;
    const wchar_t* russian;
};

namespace strings {

inline constexpr Translation untitled{L"Untitled", L"Без названия"};
inline constexpr Translation newNote{L"New note", L"Новая заметка"};
inline constexpr Translation allNotes{L"All notes", L"Все заметки"};
inline constexpr Translation notes{L"Notes", L"Заметки"};
inline constexpr Translation tags{L"Tags", L"Теги"};
inline constexpr Translation noTags{L"Tags appear after\nyou save a note", L"Теги появятся после\nсохранения заметки"};
inline constexpr Translation filterNotes{L"Filter notes", L"Фильтр заметок"};
inline constexpr Translation byTag{L"By tag", L"По тегам"};
inline constexpr Translation anySelectedTag{L"Any selected tag", L"Любой выбранный тег"};
inline constexpr Translation reset{L"Reset", L"Сбросить"};
inline constexpr Translation title{L"Title", L"Заголовок"};
inline constexpr Translation tag{L"Tag", L"Тег"};
inline constexpr Translation tagName{L"Tag name", L"Название тега"};
inline constexpr Translation addTag{L"Add tag", L"Добавить тег"};
inline constexpr Translation add{L"Add", L"Добавить"};
inline constexpr Translation save{L"Save", L"Сохранить"};
inline constexpr Translation deleteNote{L"Delete", L"Удалить"};
inline constexpr Translation cancel{L"Cancel", L"Отмена"};
inline constexpr Translation cancelDraft{L"Cancel", L"Отменить"};
inline constexpr Translation loading{L"Loading notes…", L"Загрузка заметок…"};
inline constexpr Translation createNote{L"Create a note", L"Создать заметку"};
inline constexpr Translation retry{L"Retry", L"Повторить"};
inline constexpr Translation minimize{L"Minimize", L"Свернуть"};
inline constexpr Translation maximize{L"Maximize", L"Развернуть"};
inline constexpr Translation restore{L"Restore", L"Восстановить"};
inline constexpr Translation close{L"Close", L"Закрыть"};
inline constexpr Translation draft{L"Draft", L"Черновик"};
inline constexpr Translation unsavedChanges{L"Unsaved changes", L"Есть изменения"};
inline constexpr Translation saved{L"Saved", L"Сохранено"};
inline constexpr Translation noNotes{L"No notes yet", L"Пока нет заметок"};
inline constexpr Translation noMatchingNotes{L"No notes match these tags", L"Заметок с этими тегами нет"};
inline constexpr Translation firstNoteHint{L"Create your first note and add tags.", L"Создай первую заметку и добавь к ней теги."};
inline constexpr Translation noMatchesHint{L"Choose other tags or reset the filter.", L"Выбери другие теги или сбрось фильтр."};
inline constexpr Translation discardChanges{L"Discard unsaved changes?", L"Отменить несохранённые изменения?"};
inline constexpr Translation loadErrorTitle{L"Could not load notes", L"Не удалось загрузить заметки"};
inline constexpr Translation loadFailed{L"Could not load notes.", L"Не удалось загрузить заметки."};
inline constexpr Translation saveFailed{L"Could not save the note.", L"Не удалось сохранить заметку."};
inline constexpr Translation deleteFailed{L"Could not delete the note.", L"Не удалось удалить заметку."};
inline constexpr Translation confirmDelete{L"Delete this note?", L"Удалить заметку?"};
inline constexpr Translation willDelete{L"“{}” will be deleted.", L"«{}» будет удалена."};
inline constexpr Translation irreversibleDelete{L"This cannot be undone.", L"Восстановить её будет невозможно."};

inline constexpr Translation encodeFailed{L"Could not convert Windows text to UTF-8.", L"Не удалось преобразовать текст Windows в UTF-8."};
inline constexpr Translation decodeFailed{L"The core returned invalid UTF-8 text.", L"Ядро вернуло текст с ошибкой кодировки UTF-8."};
inline constexpr Translation libraryLoadFailed{L"Could not load tagnotes.dll from the application folder.", L"Не удалось загрузить tagnotes.dll рядом с приложением."};
inline constexpr Translation incompatibleLibrary{L"Incompatible version of tagnotes.dll.", L"Несовместимая версия tagnotes.dll."};
inline constexpr Translation windowsErrorCode{L"Windows error code:", L"Код Windows:"};
inline constexpr Translation createFolderFailed{L"Could not create the notes folder:", L"Не удалось создать папку заметок:"};
inline constexpr Translation folderInUse{L"This notes folder is already open in another Tagnotes window.", L"Эта папка заметок уже открыта в другом окне Tagnotes."};
inline constexpr Translation openFolderFailed{L"Could not open the notes folder.", L"Не удалось открыть папку заметок."};
inline constexpr Translation localDataNotFound{L"Could not find the local application data folder.", L"Не удалось найти локальную папку данных пользователя."};

} // namespace strings

class WindowsText {
public:
    explicit constexpr WindowsText(LANGID displayLanguage)
        : language(PRIMARYLANGID(displayLanguage) == LANG_RUSSIAN ? UiLanguage::russian : UiLanguage::english) {}

    constexpr const wchar_t* operator()(Translation translation) const {
        return language == UiLanguage::russian ? translation.russian : translation.english;
    }

    constexpr LANGID dialogLanguage() const {
        return language == UiLanguage::russian ? MAKELANGID(LANG_RUSSIAN, SUBLANG_DEFAULT)
                                              : MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
    }

    std::wstring noteCount(size_t count) const;
    std::wstring deletionMessage(std::wstring_view title) const;

private:
    UiLanguage language;
};

const WindowsText& windowsText();

} // namespace tagnotes

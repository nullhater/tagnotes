import Foundation
import tagnotes

struct NoteText: Equatable, Sendable {
    var title: String
    var body: String
    private let separator: Character?

    init(_ text: String = "") {
        if let newline = text.firstIndex(where: \.isNewline) {
            title = String(text[..<newline])
            body = String(text[text.index(after: newline)...])
            separator = text[newline]
        } else {
            title = text
            body = ""
            separator = nil
        }
    }

    var value: String {
        if let separator {
            return title + String(separator) + body
        }
        return body.isEmpty ? title : title + "\n" + body
    }
}

struct NoteDraft: Equatable, Sendable {
    var text = NoteText()
    var tags: [String] = []

    var displayTitle: String {
        let title = text.title.trimmingCharacters(in: .whitespaces)
        return title.isEmpty ? "Без названия" : title
    }
}

struct StoredNote: Identifiable, Sendable {
    let id: String
    let draft: NoteDraft

    fileprivate init(_ dto: NoteDto) {
        id = dto.id
        draft = NoteDraft(text: NoteText(dto.text), tags: dto.tags.sorted())
    }

    var preview: String {
        draft.text.body.split(whereSeparator: \.isNewline).joined(separator: " ")
    }
}

struct NotesSnapshot: Sendable {
    let notes: [StoredNote]
    let tags: [String]
}

private final class DataDirectory: NSObject, AppDataDirectoryPort {
    let url: URL

    init(url: URL) {
        self.url = url
    }

    func getDataDirectory() -> String {
        url.path
    }
}

// Keep the Kotlin API here so its synchronous storage calls are serialized.
actor NotesStore {
    private let directory: URL
    private var api: TagNotesApi?

    init(directory: URL = .applicationSupportDirectory.appending(path: "Tagnotes")) {
        self.directory = directory
    }

    func load(tags: Set<String>) throws -> NotesSnapshot {
        let api = try open()
        let filters = tags.sorted()
        let pageSize: Int32 = 100
        var pageNumber: Int32 = 1
        var notes: [StoredNote] = []

        while true {
            let page: [NoteDto]
            if filters.isEmpty {
                page = try api.listNotes(pageNumber: pageNumber, pageSize: pageSize)
            } else {
                page = try api.listNotesByTags(tags: filters, pageNumber: pageNumber, pageSize: pageSize)
            }
            notes.append(contentsOf: page.map(StoredNote.init))
            if page.count < Int(pageSize) { break }
            pageNumber += 1
        }

        return NotesSnapshot(notes: notes, tags: api.listTags())
    }

    func save(id: String?, draft: NoteDraft) throws -> (note: StoredNote, tags: [String]) {
        let api = try open()
        let dto: NoteDto
        if let id {
            dto = try api.editNote(id: id, text: draft.text.value, tags: draft.tags)
        } else {
            dto = try api.createNote(text: draft.text.value, tags: draft.tags)
        }
        return (StoredNote(dto), api.listTags())
    }

    func delete(id: String) throws -> [String] {
        let api = try open()
        try api.deleteNotes(ids: [id])
        return api.listTags()
    }

    private func open() throws -> TagNotesApi {
        if let api { return api }
        let api = try TagNotesApp.companion.open(directoryProvider: DataDirectory(url: directory)).api
        self.api = api
        return api
    }
}

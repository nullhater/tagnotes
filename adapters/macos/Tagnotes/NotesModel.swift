import Foundation
import Observation

@MainActor
@Observable
final class NotesModel {
    private enum Navigation {
        case note(StoredNote)
        case filters(Set<String>)
        case create
        case closeDraft
    }

    private let store: NotesStore
    private var pendingNavigation: Navigation?
    private var previousNoteID: String?

    private(set) var notes: [StoredNote] = []
    private(set) var availableTags: [String] = []
    private(set) var selectedTags: Set<String> = []
    private(set) var currentNote: StoredNote?
    private(set) var isLoaded = false
    private(set) var isBusy = false

    var draft: NoteDraft?
    var errorMessage: String?
    var confirmsDiscard = false
    var confirmsDelete = false

    init(store: NotesStore = NotesStore()) {
        self.store = store
    }

    var isNewNote: Bool {
        draft != nil && currentNote == nil
    }

    var hasUnsavedChanges: Bool {
        guard let draft else { return false }
        return draft != (currentNote?.draft ?? NoteDraft())
    }

    var canSave: Bool {
        guard let draft, hasUnsavedChanges, !isBusy else { return false }
        return !draft.text.value.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }

    func load() async {
        guard !isLoaded, !isBusy else { return }
        await loadNotes(filters: [])
    }

    func choose(_ note: StoredNote) async {
        guard note.id != currentNote?.id else { return }
        await navigate(to: .note(note))
    }

    func toggleFilter(_ tag: String) async {
        var filters = selectedTags
        if filters.remove(tag) == nil { filters.insert(tag) }
        await navigate(to: .filters(filters))
    }

    func clearFilters() async {
        guard !selectedTags.isEmpty else { return }
        await navigate(to: .filters([]))
    }

    func newNote() async {
        guard isLoaded, !isNewNote else { return }
        await navigate(to: .create)
    }

    func closeDraft() async {
        await navigate(to: .closeDraft)
    }

    func discardChangesAndContinue() async {
        guard !isBusy, let destination = pendingNavigation else { return }
        pendingNavigation = nil
        // Discard the edits even if loading a new filter fails.
        draft = currentNote?.draft ?? (isNewNote ? NoteDraft() : nil)
        await go(to: destination)
    }

    func keepEditing() {
        pendingNavigation = nil
    }

    func save() async {
        guard canSave, let draft else { return }
        isBusy = true
        defer { isBusy = false }

        do {
            let result = try await store.save(id: currentNote?.id, draft: draft)
            let note = result.note
            availableTags = result.tags
            notes.removeAll { $0.id == note.id }
            if selectedTags.isEmpty || !selectedTags.isDisjoint(with: note.draft.tags) {
                notes.append(note)
                notes.sort { $0.id > $1.id }
                open(note)
            } else {
                open(notes.first)
            }
        } catch {
            report("Не удалось сохранить заметку.", error: error)
        }
    }

    func deleteCurrentNote() async {
        guard !isBusy, let note = currentNote else { return }
        isBusy = true
        defer { isBusy = false }

        do {
            availableTags = try await store.delete(id: note.id)
            let index = notes.firstIndex { $0.id == note.id } ?? 0
            notes.removeAll { $0.id == note.id }
            open(notes.isEmpty ? nil : notes[min(index, notes.count - 1)])
        } catch {
            report("Не удалось удалить заметку.", error: error)
        }
    }

    private func navigate(to destination: Navigation) async {
        guard !isBusy else { return }
        if hasUnsavedChanges {
            pendingNavigation = destination
            confirmsDiscard = true
        } else {
            await go(to: destination)
        }
    }

    private func go(to destination: Navigation) async {
        switch destination {
        case let .note(note):
            open(note)
        case let .filters(filters):
            await loadNotes(filters: filters)
        case .create:
            previousNoteID = currentNote?.id
            currentNote = nil
            draft = NoteDraft()
        case .closeDraft:
            open(notes.first { $0.id == previousNoteID } ?? notes.first)
        }
    }

    private func loadNotes(filters: Set<String>) async {
        isBusy = true
        defer { isBusy = false }

        do {
            let snapshot = try await store.load(tags: filters)
            notes = snapshot.notes
            availableTags = snapshot.tags
            selectedTags = filters
            open(notes.first { $0.id == currentNote?.id } ?? notes.first)
            isLoaded = true
        } catch {
            report("Не удалось загрузить заметки.", error: error)
        }
    }

    private func open(_ note: StoredNote?) {
        currentNote = note
        draft = note?.draft
        previousNoteID = nil
    }

    private func report(_ message: String, error: Error) {
        errorMessage = message + "\n\n" + error.localizedDescription
    }
}

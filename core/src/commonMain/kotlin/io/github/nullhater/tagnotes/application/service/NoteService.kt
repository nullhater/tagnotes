package io.github.nullhater.tagnotes.application.service

import io.github.nullhater.tagnotes.application.model.NoteData
import io.github.nullhater.tagnotes.application.model.NotesMetadata
import io.github.nullhater.tagnotes.application.port.outbound.NoteDataPort
import io.github.nullhater.tagnotes.application.port.outbound.NotesMetadataPort
import io.github.nullhater.tagnotes.domain.NewNote
import io.github.nullhater.tagnotes.domain.Note
import io.github.nullhater.tagnotes.domain.NoteId
import io.github.nullhater.tagnotes.domain.Page
import io.github.nullhater.tagnotes.domain.Tag
import kotlin.uuid.ExperimentalUuidApi
import kotlin.uuid.Uuid

class NoteService(
    private val noteDataPort: NoteDataPort,
    private val notesMetadataPort: NotesMetadataPort,
    private var notesMetadata: Map<Tag, Set<NoteId>> = notesMetadataPort.load().notesTags.toMap(),
) {

    fun init() {
        notesMetadata = notesMetadataPort.load().notesTags.toMap()
    }

    fun createNote(newNote: NewNote): Note {
        val note = Note(id = newNoteUuid(), text = newNote.text, tags = newNote.tags.toSet())
        return saveNote(note)
    }

    fun deleteNoteById(noteId: NoteId) {
        val previousData = findNoteData(noteId)
        val previousTags = getNoteTags(noteId)

        try {
            if (previousData != null) noteDataPort.deleteByNoteIdIfExist(noteId)
            updateMetadata(noteId, previousTags, emptySet())
        } catch (failure: Exception) {
            if (previousData != null) restoreNoteData(noteId, previousData, failure)
            throw failure
        }
    }

    fun editNote(note: Note): Note {
        val previousData = findNoteData(note.id)
            ?: throw NoSuchElementException("Note ${note.id.id} not found")
        val previousTags = getNoteTags(note.id)
        return saveNote(note.copy(tags = note.tags.toSet()), previousData, previousTags)
    }

    fun getAllNotes(page: Page): List<Note> {
        val noteIds = noteDataPort.getAllNoteIds()
        val requestedPageIds = sortAndCut(noteIds, page)
        return loadNotes(requestedPageIds)
    }

    fun getNoteById(noteId: NoteId): Note? {
        val data = findNoteData(noteId) ?: return null
        return Note(id = noteId, text = data.text, tags = getNoteTags(noteId))
    }

    fun getNotesByTags(tags: Set<Tag>, page: Page): List<Note> {
        val noteIds = tags.mapNotNull { tag -> notesMetadata[tag] }
            .flatten()
            .distinct()
        val requestedPageIds = sortAndCut(noteIds, page)
        return loadNotes(requestedPageIds)
    }

    fun getAllTags(): Set<Tag> = notesMetadata.keys.toSet()

    private fun saveNote(
        note: Note,
        previousData: NoteData? = null,
        previousTags: Set<Tag> = emptySet(),
    ): Note {
        try {
            noteDataPort.save(NoteData(note.text), note.id)
            updateMetadata(note.id, previousTags, note.tags)
        } catch (failure: Exception) {
            restoreNoteData(note.id, previousData, failure)
            throw failure
        }

        return note
    }

    private fun restoreNoteData(noteId: NoteId, previousData: NoteData?, failure: Exception) {
        val restoreFailure = runCatching {
            if (previousData == null) {
                noteDataPort.deleteByNoteIdIfExist(noteId)
            } else {
                noteDataPort.save(previousData, noteId)
            }
        }.exceptionOrNull()
        if (restoreFailure != null) failure.addSuppressed(restoreFailure)
    }

    private fun findNoteData(noteId: NoteId): NoteData? =
        noteDataPort.getByNoteId(setOf(noteId))[noteId]

    private fun getNoteTags(noteId: NoteId): Set<Tag> =
        notesMetadata.filterValues { noteId in it }.keys

    private fun updateMetadata(noteId: NoteId, previousTags: Set<Tag>, newTags: Set<Tag>) {
        if (previousTags == newTags) return

        val updatedMetadata = notesMetadata.toMutableMap()
        for (tag in previousTags - newTags) {
            val remainingIds = updatedMetadata[tag].orEmpty() - noteId
            if (remainingIds.isEmpty()) {
                updatedMetadata.remove(tag)
            } else {
                updatedMetadata[tag] = remainingIds
            }
        }
        for (tag in newTags - previousTags) {
            updatedMetadata[tag] = updatedMetadata[tag].orEmpty() + noteId
        }

        notesMetadataPort.saveOrUpdate(NotesMetadata(updatedMetadata))
        notesMetadata = updatedMetadata
    }

    @OptIn(ExperimentalUuidApi::class)
    private fun newNoteUuid(): NoteId = NoteId(Uuid.generateV7().toString())

    private fun sortAndCut(noteIds: Collection<NoteId>, page: Page): List<NoteId> {
        require(page.pageNumber > 0) { "Page number must be positive" }
        require(page.pageSize > 0) { "Page size must be positive" }

        val offset = (page.pageNumber - 1L) * page.pageSize
        if (offset >= noteIds.size) return emptyList()

        return noteIds.asSequence()
            .sortedByDescending { it.id }
            .drop(offset.toInt())
            .take(page.pageSize)
            .toList()
    }

    private fun loadNotes(noteIds: List<NoteId>): List<Note> {
        if (noteIds.isEmpty()) return emptyList()

        val noteDataById = noteDataPort.getByNoteId(noteIds.toSet())
        val tagsByNoteId = mutableMapOf<NoteId, MutableSet<Tag>>()
        for ((tag, taggedNoteIds) in notesMetadata) {
            for (noteId in taggedNoteIds) {
                if (noteId in noteDataById) {
                    tagsByNoteId.getOrPut(noteId) { mutableSetOf() }.add(tag)
                }
            }
        }

        return noteIds.mapNotNull { noteId ->
            val data = noteDataById[noteId] ?: return@mapNotNull null
            Note(id = noteId, text = data.text, tags = tagsByNoteId[noteId].orEmpty())
        }
    }
}

package io.github.nullhater.tagnotes.application.port.outbound

import io.github.nullhater.tagnotes.application.model.NoteData
import io.github.nullhater.tagnotes.domain.NoteId

interface NoteDataPort {
    fun save(noteData: NoteData, noteId: NoteId)
    fun getByNoteId(noteIds: Set<NoteId>): Map<NoteId, NoteData>
    fun getAllNoteIds(): Set<NoteId>
    fun deleteByNoteIdIfExist(noteId: NoteId)
}

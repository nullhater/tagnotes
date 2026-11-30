package io.github.nullhater.tagnotes.application.port.inbound

import io.github.nullhater.tagnotes.domain.Note
import io.github.nullhater.tagnotes.domain.NoteId

fun interface GetNoteByNoteIdPort {
    fun getByNoteId(noteId: NoteId): Note?
}

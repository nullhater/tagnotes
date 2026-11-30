package io.github.nullhater.tagnotes.application.port.inbound

import io.github.nullhater.tagnotes.domain.NoteId

fun interface DeleteNotesByNoteIdPort {
    fun deleteByNoteId(noteIds: Set<NoteId>)
}
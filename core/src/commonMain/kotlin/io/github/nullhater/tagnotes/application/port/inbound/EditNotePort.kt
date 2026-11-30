package io.github.nullhater.tagnotes.application.port.inbound

import io.github.nullhater.tagnotes.domain.Note

fun interface EditNotePort {
    fun edit(note: Note): Note
}
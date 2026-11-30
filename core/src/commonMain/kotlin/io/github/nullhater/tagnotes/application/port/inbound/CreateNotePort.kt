package io.github.nullhater.tagnotes.application.port.inbound

import io.github.nullhater.tagnotes.domain.NewNote
import io.github.nullhater.tagnotes.domain.Note

fun interface CreateNotePort {
    fun create(note: NewNote): Note
}
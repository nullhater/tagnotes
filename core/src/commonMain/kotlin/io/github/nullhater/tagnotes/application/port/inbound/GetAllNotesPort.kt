package io.github.nullhater.tagnotes.application.port.inbound

import io.github.nullhater.tagnotes.domain.Note
import io.github.nullhater.tagnotes.domain.Page

fun interface GetAllNotesPort {
    fun getAll(page: Page): List<Note>
}
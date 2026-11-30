package io.github.nullhater.tagnotes.application.usecase

import io.github.nullhater.tagnotes.application.port.inbound.GetAllNotesPort
import io.github.nullhater.tagnotes.application.service.NoteService
import io.github.nullhater.tagnotes.domain.Note
import io.github.nullhater.tagnotes.domain.Page

class GetAllNotesUseCase(private val noteService: NoteService) : GetAllNotesPort {
    override fun getAll(page: Page): List<Note> = noteService.getAllNotes(page)
}

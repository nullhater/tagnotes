package io.github.nullhater.tagnotes.application.usecase

import io.github.nullhater.tagnotes.application.port.inbound.EditNotePort
import io.github.nullhater.tagnotes.application.service.NoteService
import io.github.nullhater.tagnotes.domain.Note

class EditNoteUseCase(private val noteService: NoteService) : EditNotePort {
    override fun edit(note: Note): Note = noteService.editNote(note)
}

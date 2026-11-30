package io.github.nullhater.tagnotes.application.usecase

import io.github.nullhater.tagnotes.application.port.inbound.CreateNotePort
import io.github.nullhater.tagnotes.application.service.NoteService
import io.github.nullhater.tagnotes.domain.NewNote
import io.github.nullhater.tagnotes.domain.Note

class CreateNoteUseCase(private val noteService: NoteService) : CreateNotePort {
    override fun create(note: NewNote): Note = noteService.createNote(note)
}

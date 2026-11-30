package io.github.nullhater.tagnotes.application.usecase

import io.github.nullhater.tagnotes.application.port.inbound.GetNoteByNoteIdPort
import io.github.nullhater.tagnotes.application.service.NoteService
import io.github.nullhater.tagnotes.domain.Note
import io.github.nullhater.tagnotes.domain.NoteId

class GetNoteByNoteIdUseCase(private val noteService: NoteService) : GetNoteByNoteIdPort {
    override fun getByNoteId(noteId: NoteId): Note? = noteService.getNoteById(noteId)
}

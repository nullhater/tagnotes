package io.github.nullhater.tagnotes.application.usecase

import io.github.nullhater.tagnotes.application.port.inbound.DeleteNotesByNoteIdPort
import io.github.nullhater.tagnotes.application.service.NoteService
import io.github.nullhater.tagnotes.domain.NoteId

class DeleteNotesByNoteIdUseCase(private val noteService: NoteService) : DeleteNotesByNoteIdPort {
    override fun deleteByNoteId(noteIds: Set<NoteId>) {
        noteIds.forEach(noteService::deleteNoteById)
    }
}

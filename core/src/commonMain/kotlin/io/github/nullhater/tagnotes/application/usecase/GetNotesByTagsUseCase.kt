package io.github.nullhater.tagnotes.application.usecase

import io.github.nullhater.tagnotes.application.port.inbound.GetNotesByTagsPort
import io.github.nullhater.tagnotes.application.service.NoteService
import io.github.nullhater.tagnotes.domain.Note
import io.github.nullhater.tagnotes.domain.Page
import io.github.nullhater.tagnotes.domain.Tag

class GetNotesByTagsUseCase(private val noteService: NoteService) : GetNotesByTagsPort {
    override fun getByTags(tags: Set<Tag>, page: Page): List<Note> = noteService.getNotesByTags(tags, page)
}

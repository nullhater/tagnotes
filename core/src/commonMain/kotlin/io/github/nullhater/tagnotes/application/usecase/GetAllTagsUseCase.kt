package io.github.nullhater.tagnotes.application.usecase

import io.github.nullhater.tagnotes.application.port.inbound.GetAllTagsPort
import io.github.nullhater.tagnotes.application.service.NoteService
import io.github.nullhater.tagnotes.domain.Tag

class GetAllTagsUseCase(private val noteService: NoteService) : GetAllTagsPort {
    override fun getAll(): Set<Tag> = noteService.getAllTags()
}

package io.github.nullhater.tagnotes.application.port.inbound

import io.github.nullhater.tagnotes.domain.Note
import io.github.nullhater.tagnotes.domain.Page
import io.github.nullhater.tagnotes.domain.Tag

fun interface GetNotesByTagsPort {
    fun getByTags(tags: Set<Tag>, page: Page): List<Note>
}
package io.github.nullhater.tagnotes.application.model

import io.github.nullhater.tagnotes.domain.NoteId
import io.github.nullhater.tagnotes.domain.Tag

data class NotesMetadata(
    val notesTags: Map<Tag, Set<NoteId>>
)

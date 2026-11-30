package io.github.nullhater.tagnotes.domain

data class Note(
    val id: NoteId,
    val text: String,
    val tags: Set<Tag>
)

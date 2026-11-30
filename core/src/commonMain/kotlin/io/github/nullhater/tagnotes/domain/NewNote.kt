package io.github.nullhater.tagnotes.domain

data class NewNote(
    val text: String,
    val tags: Set<Tag>
)

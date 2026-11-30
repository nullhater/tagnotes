package io.github.nullhater.tagnotes.api

data class NoteDto(
    val id: String,
    val text: String,
    val tags: List<String>,
)

package io.github.nullhater.tagnotes.api

import io.github.nullhater.tagnotes.application.port.inbound.CreateNotePort
import io.github.nullhater.tagnotes.application.port.inbound.DeleteNotesByNoteIdPort
import io.github.nullhater.tagnotes.application.port.inbound.EditNotePort
import io.github.nullhater.tagnotes.application.port.inbound.GetAllNotesPort
import io.github.nullhater.tagnotes.application.port.inbound.GetAllTagsPort
import io.github.nullhater.tagnotes.application.port.inbound.GetNoteByNoteIdPort
import io.github.nullhater.tagnotes.application.port.inbound.GetNotesByTagsPort
import io.github.nullhater.tagnotes.domain.NewNote
import io.github.nullhater.tagnotes.domain.Note
import io.github.nullhater.tagnotes.domain.NoteId
import io.github.nullhater.tagnotes.domain.Page
import io.github.nullhater.tagnotes.domain.Tag

class TagNotesApi internal constructor(
    private val createNotePort: CreateNotePort,
    private val editNotePort: EditNotePort,
    private val deleteNotesPort: DeleteNotesByNoteIdPort,
    private val getNoteByNoteIdPort: GetNoteByNoteIdPort,
    private val getAllNotesPort: GetAllNotesPort,
    private val getNotesByTagsPort: GetNotesByTagsPort,
    private val getAllTagsPort: GetAllTagsPort,
) {
    @Throws(Exception::class)
    fun createNote(text: String, tags: List<String>): NoteDto =
        createNotePort.create(NewNote(text, tags.toTags())).toDto()

    @Throws(Exception::class)
    fun editNote(id: String, text: String, tags: List<String>): NoteDto =
        editNotePort.edit(Note(NoteId(id), text, tags.toTags())).toDto()

    @Throws(Exception::class)
    fun deleteNotes(ids: List<String>) {
        deleteNotesPort.deleteByNoteId(ids.mapTo(mutableSetOf(), ::NoteId))
    }

    @Throws(Exception::class)
    fun findNote(id: String): NoteDto? =
        getNoteByNoteIdPort.getByNoteId(NoteId(id))?.toDto()

    @Throws(Exception::class)
    fun listNotes(pageNumber: Int, pageSize: Int): List<NoteDto> =
        getAllNotesPort.getAll(Page(pageNumber, pageSize)).map(Note::toDto)

    @Throws(Exception::class)
    fun listNotesByTags(tags: List<String>, pageNumber: Int, pageSize: Int): List<NoteDto> =
        getNotesByTagsPort.getByTags(tags.toTags(), Page(pageNumber, pageSize)).map(Note::toDto)

    fun listTags(): List<String> = getAllTagsPort.getAll().map(Tag::value).sorted()
}

private fun List<String>.toTags(): Set<Tag> = mapTo(mutableSetOf(), ::Tag)

private fun Note.toDto(): NoteDto = NoteDto(id.id, text, tags.map { it.value })

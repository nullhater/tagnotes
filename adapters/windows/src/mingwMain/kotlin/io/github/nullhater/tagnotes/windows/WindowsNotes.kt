package io.github.nullhater.tagnotes.windows

import io.github.nullhater.tagnotes.TagNotesApp
import io.github.nullhater.tagnotes.api.NoteDto
import io.github.nullhater.tagnotes.api.TagNotesApi

// Adapt Kotlin collections and exceptions to the generated C API used by NotesStore.cpp.
class WindowsTags {
    internal val values = mutableListOf<String>()

    fun add(tag: String) {
        values.add(tag)
    }
}

class WindowsNotesResult internal constructor(
    val error: String? = null,
    private val notes: List<NoteDto> = emptyList(),
    private val tags: List<String> = emptyList(),
) {
    val noteCount: Int get() = notes.size
    val tagCount: Int get() = tags.size

    fun note(index: Int): WindowsNote = WindowsNote(notes[index])
    fun tag(index: Int): String = tags[index]
}

class WindowsNote internal constructor(private val note: NoteDto) {
    val id: String get() = note.id
    val text: String get() = note.text
    val tagCount: Int get() = note.tags.size

    fun tag(index: Int): String = note.tags[index]
}

class WindowsNotes(directory: String) {
    private val api by lazy { TagNotesApp.open { directory }.api }

    fun load(filters: WindowsTags): WindowsNotesResult = execute { api ->
        val pageSize = 100
        val notes = buildList {
            var pageNumber = 1
            while (true) {
                val page = if (filters.values.isEmpty()) {
                    api.listNotes(pageNumber, pageSize)
                } else {
                    api.listNotesByTags(filters.values, pageNumber, pageSize)
                }
                addAll(page)
                if (page.size < pageSize) break
                pageNumber++
            }
        }
        WindowsNotesResult(notes = notes, tags = api.listTags())
    }

    fun save(id: String?, text: String, tags: WindowsTags): WindowsNotesResult = execute { api ->
        val note = if (id == null) {
            api.createNote(text, tags.values)
        } else {
            api.editNote(id, text, tags.values)
        }
        WindowsNotesResult(notes = listOf(note), tags = api.listTags())
    }

    fun delete(id: String): WindowsNotesResult = execute { api ->
        api.deleteNotes(listOf(id))
        WindowsNotesResult(tags = api.listTags())
    }

    private inline fun execute(action: (TagNotesApi) -> WindowsNotesResult): WindowsNotesResult =
        try {
            action(api)
        } catch (failure: Exception) {
            WindowsNotesResult(error = failure.message ?: failure.toString())
        }
}

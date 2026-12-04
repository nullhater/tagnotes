package io.github.nullhater.tagnotes

import io.github.nullhater.tagnotes.api.TagNotesApi
import io.github.nullhater.tagnotes.application.port.inbound.CreateNotePort
import io.github.nullhater.tagnotes.application.port.inbound.DeleteNotesByNoteIdPort
import io.github.nullhater.tagnotes.application.port.inbound.EditNotePort
import io.github.nullhater.tagnotes.application.port.inbound.GetAllNotesPort
import io.github.nullhater.tagnotes.application.port.inbound.GetAllTagsPort
import io.github.nullhater.tagnotes.application.port.inbound.GetNoteByNoteIdPort
import io.github.nullhater.tagnotes.application.port.inbound.GetNotesByTagsPort
import io.github.nullhater.tagnotes.application.port.outbound.AppDataDirectoryPort
import io.github.nullhater.tagnotes.application.service.NoteService
import io.github.nullhater.tagnotes.application.usecase.CreateNoteUseCase
import io.github.nullhater.tagnotes.application.usecase.DeleteNotesByNoteIdUseCase
import io.github.nullhater.tagnotes.application.usecase.EditNoteUseCase
import io.github.nullhater.tagnotes.application.usecase.GetAllNotesUseCase
import io.github.nullhater.tagnotes.application.usecase.GetAllTagsUseCase
import io.github.nullhater.tagnotes.application.usecase.GetNoteByNoteIdUseCase
import io.github.nullhater.tagnotes.application.usecase.GetNotesByTagsUseCase
import io.github.nullhater.tagnotes.storage.FileNoteDataStorage
import io.github.nullhater.tagnotes.storage.FileNotesMetadataStorage
import okio.FileSystem
import okio.Path.Companion.toPath

class TagNotesApp private constructor(noteService: NoteService) {
    val createNote: CreateNotePort = CreateNoteUseCase(noteService)
    val editNote: EditNotePort = EditNoteUseCase(noteService)
    val deleteNotesByNoteId: DeleteNotesByNoteIdPort = DeleteNotesByNoteIdUseCase(noteService)
    val getNoteByNoteId: GetNoteByNoteIdPort = GetNoteByNoteIdUseCase(noteService)
    val getAllNotes: GetAllNotesPort = GetAllNotesUseCase(noteService)
    val getNotesByTags: GetNotesByTagsPort = GetNotesByTagsUseCase(noteService)
    val getAllTags: GetAllTagsPort = GetAllTagsUseCase(noteService)

    val api = TagNotesApi(
        createNotePort = createNote,
        editNotePort = editNote,
        deleteNotesPort = deleteNotesByNoteId,
        getNoteByNoteIdPort = getNoteByNoteId,
        getAllNotesPort = getAllNotes,
        getNotesByTagsPort = getNotesByTags,
        getAllTagsPort = getAllTags,
    )

    companion object {
        @Throws(Exception::class)
        fun open(directoryProvider: AppDataDirectoryPort): TagNotesApp {
            val directory = directoryProvider.getDataDirectory()
            require(directory.isNotBlank()) { "App data directory must not be blank" }

            val root = directory.toPath()
            val notesDirectory = root / "notes"
            val fileSystem = FileSystem.SYSTEM
            fileSystem.createDirectories(notesDirectory)

            val noteService = NoteService(
                noteDataPort = FileNoteDataStorage(fileSystem, notesDirectory),
                notesMetadataPort = FileNotesMetadataStorage(fileSystem, root / "tags.json"),
            )
            return TagNotesApp(noteService)
        }
    }
}

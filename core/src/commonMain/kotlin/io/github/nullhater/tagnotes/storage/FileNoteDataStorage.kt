package io.github.nullhater.tagnotes.storage

import io.github.nullhater.tagnotes.application.model.NoteData
import io.github.nullhater.tagnotes.application.port.outbound.NoteDataPort
import io.github.nullhater.tagnotes.domain.NoteId
import kotlin.uuid.Uuid
import okio.FileSystem
import okio.Path

private const val NOTE_FILE_SUFFIX = ".txt"

internal class FileNoteDataStorage(
    private val fileSystem: FileSystem,
    private val directory: Path,
) : NoteDataPort {
    override fun save(noteData: NoteData, noteId: NoteId) {
        val path = requireNotNull(notePath(noteId)) { "Invalid note ID: ${noteId.id}" }
        fileSystem.writeUtf8Atomically(path, noteData.text)
    }

    override fun getByNoteId(noteIds: Set<NoteId>): Map<NoteId, NoteData> = buildMap {
        for (noteId in noteIds) {
            val path = notePath(noteId) ?: continue
            val text = fileSystem.readUtf8OrNull(path) ?: continue
            put(noteId, NoteData(text))
        }
    }

    override fun getAllNoteIds(): Set<NoteId> = buildSet {
        for (path in fileSystem.list(directory)) {
            if (!path.name.endsWith(NOTE_FILE_SUFFIX)) continue

            val id = path.name.removeSuffix(NOTE_FILE_SUFFIX)
            if (isCanonicalUuid(id) && fileSystem.metadataOrNull(path)?.isRegularFile == true) {
                add(NoteId(id))
            }
        }
    }

    override fun deleteByNoteIdIfExist(noteId: NoteId) {
        val path = notePath(noteId) ?: return
        fileSystem.delete(path)
    }

    private fun notePath(noteId: NoteId): Path? =
        if (isCanonicalUuid(noteId.id)) directory / "${noteId.id}$NOTE_FILE_SUFFIX" else null

    private fun isCanonicalUuid(id: String): Boolean = Uuid.parseHexDashOrNull(id)?.toString() == id
}

package io.github.nullhater.tagnotes.storage

import io.github.nullhater.tagnotes.application.model.NotesMetadata
import io.github.nullhater.tagnotes.application.port.outbound.NotesMetadataPort
import io.github.nullhater.tagnotes.domain.NoteId
import io.github.nullhater.tagnotes.domain.Tag
import kotlinx.serialization.builtins.MapSerializer
import kotlinx.serialization.builtins.SetSerializer
import kotlinx.serialization.builtins.serializer
import kotlinx.serialization.json.Json
import okio.FileSystem
import okio.Path

internal class FileNotesMetadataStorage(
    private val fileSystem: FileSystem,
    private val path: Path,
) : NotesMetadataPort {
    private val serializer = MapSerializer(String.serializer(), SetSerializer(String.serializer()))

    override fun saveOrUpdate(metadata: NotesMetadata) {
        val tags = metadata.notesTags.entries.associate { (tag, noteIds) ->
            tag.value to noteIds.mapTo(mutableSetOf()) { it.id }
        }
        fileSystem.writeUtf8Atomically(path, Json.encodeToString(serializer, tags))
    }

    override fun load(): NotesMetadata {
        val text = fileSystem.readUtf8OrNull(path) ?: return NotesMetadata(emptyMap())
        val tags = Json.decodeFromString(serializer, text)
        return NotesMetadata(tags.entries.associate { (tag, ids) ->
            Tag(tag) to ids.mapTo(mutableSetOf(), ::NoteId)
        })
    }
}

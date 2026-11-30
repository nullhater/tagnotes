package io.github.nullhater.tagnotes.application.port.outbound

import io.github.nullhater.tagnotes.application.model.NotesMetadata

interface NotesMetadataPort {
    fun saveOrUpdate(metadata: NotesMetadata)
    fun load(): NotesMetadata
}
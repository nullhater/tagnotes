package io.github.nullhater.tagnotes.storage

import kotlin.uuid.Uuid
import okio.FileNotFoundException
import okio.FileSystem
import okio.Path

internal fun FileSystem.readUtf8OrNull(path: Path): String? =
    try {
        read(path) { readUtf8() }
    } catch (_: FileNotFoundException) {
        null
    }

internal fun FileSystem.writeUtf8Atomically(path: Path, text: String) {
    val directory = requireNotNull(path.parent)
    val temporaryPath = directory / ".${path.name}.${Uuid.random()}.tmp"
    try {
        write(temporaryPath, mustCreate = true) { writeUtf8(text) }
        atomicMove(temporaryPath, path)
    } catch (failure: Exception) {
        val cleanupFailure = runCatching { delete(temporaryPath) }.exceptionOrNull()
        if (cleanupFailure != null) failure.addSuppressed(cleanupFailure)
        throw failure
    }
}

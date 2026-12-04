package io.github.nullhater.tagnotes.application.port.inbound

import io.github.nullhater.tagnotes.domain.Tag

fun interface GetAllTagsPort {
    fun getAll(): Set<Tag>
}

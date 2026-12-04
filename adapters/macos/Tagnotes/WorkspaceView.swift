import SwiftUI

struct WorkspaceView: View {
    @Bindable var model: NotesModel

    var body: some View {
        NavigationSplitView {
            TagSidebar(model: model)
                .navigationSplitViewColumnWidth(min: 180, ideal: 212, max: 280)
        } content: {
            NoteList(model: model)
                .navigationSplitViewColumnWidth(min: 240, ideal: 324, max: 450)
        } detail: {
            NoteEditor(model: model)
                .frame(minWidth: 420)
        }
        .navigationSplitViewStyle(.balanced)
        .task { await model.load() }
        .alert("Отменить несохранённые изменения?", isPresented: $model.confirmsDiscard) {
            Button("Продолжить редактирование", role: .cancel) { model.keepEditing() }
            Button("Отменить изменения", role: .destructive) {
                Task { await model.discardChangesAndContinue() }
            }
        }
        .alert("Удалить заметку?", isPresented: $model.confirmsDelete, presenting: model.currentNote) { _ in
            Button("Отмена", role: .cancel) {}
            Button("Удалить", role: .destructive) { Task { await model.deleteCurrentNote() } }
        } message: { note in
            Text("«\(note.draft.displayTitle)» будет удалена без возможности восстановления.")
        }
        .alert("Ошибка Tagnotes", isPresented: Binding(
            get: { model.errorMessage != nil },
            set: { if !$0 { model.errorMessage = nil } }
        ), presenting: model.errorMessage) { _ in
            Button("ОК", role: .cancel) {}
        } message: { message in
            Text(message)
        }
    }
}

private struct TagSidebar: View {
    let model: NotesModel

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Label {
                Text("Tagnotes").font(.system(size: 23, weight: .bold))
            } icon: {
                Image(systemName: "square.and.pencil")
                    .font(.system(size: 17, weight: .semibold))
                    .foregroundStyle(Palette.sidebar)
                    .frame(width: 34, height: 34)
                    .background(Palette.lime, in: RoundedRectangle(cornerRadius: 9))
            }
            .foregroundStyle(.white)
            .padding(.horizontal, 4)

            Button {
                Task { await model.newNote() }
            } label: {
                HStack {
                    Label("Новая заметка", systemImage: "plus")
                    Spacer(minLength: 4)
                    Text("⌘N").font(.caption2).accessibilityHidden(true)
                }
            }
            .buttonStyle(ActionButtonStyle(fill: Palette.lime, text: Palette.sidebar))
            .disabled(!model.isLoaded || model.isBusy || model.isNewNote)

            ScrollView {
                LazyVStack(alignment: .leading, spacing: 4) {
                    row("Все заметки", isSelected: model.selectedTags.isEmpty) {
                        Image(systemName: "doc.on.doc").foregroundStyle(Palette.lime)
                    } action: {
                        Task { await model.clearFilters() }
                    }

                    Text("Теги")
                        .font(.caption.weight(.medium))
                        .foregroundStyle(Palette.sidebarMuted)
                        .padding(.horizontal, 12)
                        .padding(.top, 6)
                        .padding(.bottom, 2)

                    if model.isLoaded && model.availableTags.isEmpty {
                        Text("Теги появятся в списке после сохранения заметки.")
                            .font(.caption)
                            .foregroundStyle(Palette.sidebarMuted)
                            .fixedSize(horizontal: false, vertical: true)
                            .padding(.horizontal, 12)
                    }

                    ForEach(model.availableTags, id: \.self) { tag in
                        row(tag, isSelected: model.selectedTags.contains(tag), showsCheckmark: true) {
                            Circle().fill(Palette.tag(tag)).frame(width: 7, height: 7)
                        } action: {
                            Task { await model.toggleFilter(tag) }
                        }
                    }
                }
            }
            .disabled(model.isBusy)
        }
        .padding(.horizontal, 14)
        .padding(.top, 24)
        .padding(.bottom, 12)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(Palette.sidebar)
    }

    private func row<Icon: View>(
        _ title: String,
        isSelected: Bool,
        showsCheckmark: Bool = false,
        @ViewBuilder icon: () -> Icon,
        action: @escaping () -> Void
    ) -> some View {
        Button(action: action) {
            HStack(spacing: 9) {
                icon().frame(width: 16)
                Text(title).lineLimit(1)
                Spacer(minLength: 4)
                if isSelected && showsCheckmark {
                    Image(systemName: "checkmark")
                        .font(.caption2.weight(.semibold))
                        .foregroundStyle(Palette.lime)
                }
            }
            .font(.system(size: 13, weight: isSelected ? .semibold : .regular))
            .foregroundStyle(isSelected ? .white : Palette.sidebarMuted)
            .padding(.horizontal, 10)
            .frame(height: 34)
            .background(isSelected ? Palette.sidebarSelected : .clear, in: RoundedRectangle(cornerRadius: 7))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(isSelected ? .isSelected : [])
        .help(title)
    }
}

private struct NoteList: View {
    let model: NotesModel

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            header

            ScrollView {
                LazyVStack(spacing: 5) {
                    if model.isNewNote {
                        HStack(spacing: 8) {
                            Image(systemName: "square.and.pencil")
                            Text("Новая заметка").fontWeight(.semibold)
                            Spacer()
                        }
                        .foregroundStyle(Palette.accent)
                        .padding(12)
                        .background(Palette.selected, in: RoundedRectangle(cornerRadius: 9))
                    }

                    ForEach(model.notes) { note in
                        card(note)
                    }
                }
                .padding(.horizontal, 12)
                .padding(.bottom, 12)
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(Palette.list)
    }

    private var header: some View {
        VStack(alignment: .leading, spacing: 7) {
            HStack {
                Text(model.selectedTags.isEmpty ? "Заметки" : "По тегам")
                    .font(.system(size: 23, weight: .bold))
                    .foregroundStyle(Palette.ink)
                Spacer()
                if !model.selectedTags.isEmpty {
                    Button("Сбросить") { Task { await model.clearFilters() } }
                        .buttonStyle(.plain)
                        .foregroundStyle(Palette.accent)
                        .disabled(model.isBusy)
                }
            }
            if model.isLoaded {
                Text(noteCount)
                    .font(.caption)
                    .foregroundStyle(Palette.muted)
            }
            if !model.selectedTags.isEmpty {
                ScrollView(.horizontal) {
                    HStack(spacing: 6) {
                        ForEach(model.selectedTags.sorted(), id: \.self) { tag in
                            TagPill(tag: tag) { Task { await model.toggleFilter(tag) } }
                        }
                    }
                }
                .scrollIndicators(.hidden)
                .disabled(model.isBusy)
            }
        }
        .padding(.horizontal, 22)
        .padding(.top, 24)
        .padding(.bottom, 15)
    }

    private var noteCount: String {
        let count = model.notes.count
        let noun: String
        switch (count % 10, count % 100) {
        case (_, 11...14): noun = "заметок"
        case (1, _): noun = "заметка"
        case (2...4, _): noun = "заметки"
        default: noun = "заметок"
        }
        return "\(count) \(noun)"
    }

    private func card(_ note: StoredNote) -> some View {
        let isSelected = model.currentNote?.id == note.id
        return Button {
            Task { await model.choose(note) }
        } label: {
            VStack(alignment: .leading, spacing: 5) {
                Text(note.draft.displayTitle)
                    .font(.system(size: 14, weight: .semibold))
                    .foregroundStyle(Palette.ink)
                    .lineLimit(1)
                if !note.preview.isEmpty {
                    Text(note.preview)
                        .font(.system(size: 12))
                        .foregroundStyle(Palette.muted)
                        .lineLimit(1)
                }
                if !note.draft.tags.isEmpty {
                    ViewThatFits(in: .horizontal) {
                        HStack(spacing: 5) {
                            ForEach(note.draft.tags, id: \.self) { TagPill(tag: $0) }
                        }
                        Text(note.draft.tags.joined(separator: " · "))
                            .font(.caption)
                            .foregroundStyle(Palette.muted)
                            .lineLimit(1)
                    }
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 13)
            .padding(.vertical, 10)
            .background(isSelected ? Palette.selected : .clear, in: RoundedRectangle(cornerRadius: 9))
            .overlay(alignment: .leading) {
                if isSelected {
                    Capsule()
                        .fill(Palette.accent)
                        .frame(width: 3, height: 46)
                }
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(isSelected ? .isSelected : [])
        .disabled(model.isBusy)
    }
}

private struct NoteEditor: View {
    @Bindable var model: NotesModel

    var body: some View {
        Group {
            if let draft = Binding($model.draft) {
                VStack(spacing: 0) {
                    actions
                    Divider().overlay(Palette.line)
                    DraftFields(draft: draft)
                        .id(model.currentNote?.id)
                        .disabled(model.isBusy)
                }
            } else if !model.isLoaded && model.isBusy {
                ProgressView("Загрузка заметок…")
            } else if !model.isLoaded {
                placeholder("Не удалось открыть заметки", icon: "exclamationmark.circle") {
                    Button("Повторить") { Task { await model.load() } }
                        .buttonStyle(ActionButtonStyle(fill: Palette.accent, text: .white))
                }
            } else if model.selectedTags.isEmpty {
                placeholder("Пока нет заметок", icon: "square.and.pencil") {
                    Text("Создай первую заметку и добавь к ней теги.")
                        .foregroundStyle(Palette.muted)
                    Button {
                        Task { await model.newNote() }
                    } label: {
                        Label("Создать заметку", systemImage: "plus")
                    }
                    .buttonStyle(ActionButtonStyle(fill: Palette.accent, text: .white))
                    .disabled(model.isBusy)
                }
            } else {
                placeholder("Ничего не найдено", icon: "tag") {
                    Text("Для выбранных тегов пока нет заметок.")
                        .foregroundStyle(Palette.muted)
                    Button("Сбросить фильтры") { Task { await model.clearFilters() } }
                        .buttonStyle(ActionButtonStyle(fill: Palette.accent, text: .white))
                        .disabled(model.isBusy)
                }
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Palette.paper)
    }

    private var actions: some View {
        HStack(spacing: 10) {
            Label(status, systemImage: model.hasUnsavedChanges || model.isNewNote ? "circle.fill" : "checkmark")
                .font(.caption.weight(.medium))
                .foregroundStyle(Palette.muted)
            Spacer()
            if model.isNewNote {
                Button("Отменить") { Task { await model.closeDraft() } }
                    .buttonStyle(ActionButtonStyle(fill: Palette.list, text: Palette.ink))
                    .disabled(model.isBusy)
            } else {
                Button {
                    model.confirmsDelete = true
                } label: {
                    Label("Удалить", systemImage: "trash")
                }
                .buttonStyle(ActionButtonStyle(fill: .clear, text: Palette.muted))
                .disabled(model.isBusy)
            }
            Button("Сохранить") { Task { await model.save() } }
                .buttonStyle(ActionButtonStyle(fill: Palette.accent, text: .white))
                .disabled(!model.canSave)
        }
        .padding(.horizontal, 22)
        .frame(height: 58)
    }

    private var status: String {
        if model.isNewNote { return "Черновик" }
        return model.hasUnsavedChanges ? "Есть изменения" : "Сохранено"
    }

    private func placeholder<Actions: View>(
        _ title: String,
        icon: String,
        @ViewBuilder actions: () -> Actions
    ) -> some View {
        VStack(spacing: 14) {
            Image(systemName: icon)
                .font(.system(size: 25, weight: .medium))
                .foregroundStyle(Palette.accent)
                .frame(width: 58, height: 58)
                .background(Palette.selected, in: RoundedRectangle(cornerRadius: 14))
                .accessibilityHidden(true)
            Text(title)
                .font(.system(size: 26, weight: .bold))
                .foregroundStyle(Palette.ink)
            actions()
        }
        .multilineTextAlignment(.center)
        .padding(24)
    }
}

private struct DraftFields: View {
    @Binding var draft: NoteDraft
    @State private var showsTagField = false
    @State private var newTag = ""
    @FocusState private var tagFieldFocused: Bool

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            TextField("Заголовок", text: $draft.text.title)
                .textFieldStyle(.plain)
                .font(.system(size: 37, weight: .bold))
                .foregroundStyle(Palette.ink)

            HStack(spacing: 8) {
                Text("Теги")
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(Palette.muted)
                ScrollView(.horizontal) {
                    HStack(spacing: 6) {
                        ForEach(draft.tags, id: \.self) { tag in
                            TagPill(tag: tag) { draft.tags.removeAll { $0 == tag } }
                        }

                        Button {
                            newTag = ""
                            showsTagField = true
                        } label: {
                            Label("Тег", systemImage: "plus")
                        }
                        .buttonStyle(ActionButtonStyle(fill: Palette.list, text: Palette.ink))
                        .accessibilityLabel("Добавить тег")
                        .popover(isPresented: $showsTagField, arrowEdge: .bottom) {
                            tagInput
                        }
                    }
                }
                .scrollIndicators(.hidden)
            }

            Divider().overlay(Palette.line)

            TextEditor(text: $draft.text.body)
                .font(.system(size: 17))
                .foregroundStyle(Palette.ink)
                .scrollContentBackground(.hidden)
                .accessibilityLabel("Текст заметки")
                .padding(.leading, -4)
        }
        .padding(.top, 42)
        .padding(.horizontal, 38)
        .padding(.bottom, 18)
    }

    private var tagInput: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Добавить тег").font(.headline)
            TextField("Название тега", text: $newTag)
                .textFieldStyle(.roundedBorder)
                .focused($tagFieldFocused)
                .onSubmit(addTag)
            HStack {
                Spacer()
                Button("Отмена") { showsTagField = false }
                    .keyboardShortcut(.cancelAction)
                Button("Добавить", action: addTag)
                    .keyboardShortcut(.defaultAction)
                    .disabled(!canAddTag)
            }
        }
        .padding(16)
        .frame(width: 270)
        .onAppear { tagFieldFocused = true }
    }

    private var cleanedTag: String {
        newTag.trimmingCharacters(in: .whitespacesAndNewlines)
    }

    private var canAddTag: Bool {
        !cleanedTag.isEmpty && !draft.tags.contains(cleanedTag)
    }

    private func addTag() {
        guard canAddTag else { return }
        draft.tags = (draft.tags + [cleanedTag]).sorted()
        showsTagField = false
    }
}

private struct TagPill: View {
    let tag: String
    var onRemove: (() -> Void)?

    var body: some View {
        let color = Palette.tag(tag)
        HStack(spacing: 5) {
            Circle().fill(color).frame(width: 6, height: 6)
            Text(tag).lineLimit(1)
            if let onRemove {
                Button(action: onRemove) {
                    Image(systemName: "xmark").font(.system(size: 8, weight: .medium))
                }
                .buttonStyle(.plain)
                .accessibilityLabel("Убрать тег «\(tag)»")
            }
        }
        .font(.caption)
        .foregroundStyle(Palette.ink)
        .padding(.horizontal, 7)
        .padding(.vertical, 4)
        .background(color.opacity(0.2), in: RoundedRectangle(cornerRadius: 5))
    }
}

private struct ActionButtonStyle: ButtonStyle {
    @Environment(\.isEnabled) private var isEnabled

    let fill: Color
    let text: Color

    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(.system(size: 13, weight: .semibold))
            .padding(.horizontal, 11)
            .padding(.vertical, 8)
            .foregroundStyle(text)
            .background(fill, in: RoundedRectangle(cornerRadius: 7))
            .opacity(isEnabled ? (configuration.isPressed ? 0.75 : 1) : 0.45)
            .contentShape(Rectangle())
    }
}

private enum Palette {
    static let sidebar = color(0x26362D)
    static let sidebarSelected = color(0x36483B)
    static let sidebarMuted = color(0xBCC9BA)
    static let lime = color(0xD9EBAF)
    static let paper = color(0xFFFEFA)
    static let list = color(0xF7F8F2)
    static let ink = color(0x202A23)
    static let muted = color(0x5D6B5D)
    static let line = color(0xE0E6DC)
    static let accent = color(0x34532F)
    static let selected = color(0xEAF1E5)

    private static let tagColors: [UInt32] = [0x6E9A63, 0xA68AB8, 0xCC9173, 0x80A6BC, 0xC6A55F]

    static func tag(_ name: String) -> Color {
        let index = name.utf8.reduce(0) { ($0 * 31 + Int($1)) % tagColors.count }
        return color(tagColors[index])
    }

    private static func color(_ hex: UInt32) -> Color {
        Color(
            red: Double((hex >> 16) & 255) / 255,
            green: Double((hex >> 8) & 255) / 255,
            blue: Double(hex & 255) / 255
        )
    }
}

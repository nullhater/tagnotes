import SwiftUI

@main
struct TagnotesDesktopApp: App {
    @State private var model = NotesModel()

    var body: some Scene {
        Window("Tagnotes", id: "notes") {
            WorkspaceView(model: model)
                .frame(minWidth: 920, minHeight: 560)
                .preferredColorScheme(.light)
        }
        .defaultSize(width: 1280, height: 800)
        .windowResizability(.contentMinSize)
        .commands {
            CommandGroup(replacing: .newItem) {
                Button("Новая заметка") { Task { await model.newNote() } }
                    .keyboardShortcut("n")
                    .disabled(!model.isLoaded || model.isBusy || model.isNewNote)

                Button("Сохранить заметку") { Task { await model.save() } }
                    .keyboardShortcut("s")
                    .disabled(!model.canSave)
            }
        }
    }
}

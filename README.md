# Tagnotes

Tagnotes is a desktop notes app with custom tags and tag filtering. As a late-2026 reference project, it demonstrates how to build for multiple desktop platforms by compiling the shared application logic with Kotlin/Native and giving each platform its own native interface. Fast startup, responsive interactions, and modest memory use are the design goals. [Kotlin/Native overview](https://kotlinlang.org/docs/native-overview.html)

Hexagonal architecture gives the shared core and the platform adapters a clear boundary. The core defines the operations and storage contracts. Each adapter connects those contracts to its operating system and UI toolkit. The current implementation uses SwiftUI and targets Apple silicon Macs with macOS 14 or later.

## Delegate platform adapters to AI

Once the ports and their behavior are defined, hand the adapter implementation to an AI coding agent. Much of the work follows a repeatable pattern. Bind controls to existing operations, map the API's data to view state, and surface errors in the platform's usual way.

1. Define the shared behavior and port contracts in the core.
2. Keep the editable UI design in version control alongside the code. Tagnotes stores its [Pencil mockup](design/Tagnotes.pen) in `design/` so the agent can find the layouts, editor states, and interaction patterns in the same checkout as the core.
3. Give the agent the core API, the shared design, and scenarios to verify. Reuse the design for each platform and ask the agent to implement it with that platform's native controls and conventions.
4. Review the generated adapter and test those scenarios on the actual platform. For Tagnotes, that includes editing a note, reopening the app, and filtering by multiple tags.

The macOS adapter was built this way using the existing Kotlin API and the Pencil mockup.

### From one design to platform adapters

```mermaid
flowchart TB
    Design["Pencil design<br/>design/Tagnotes.pen"]
    Contract["Kotlin core<br/>TagNotesApi and ports"]
    Scenarios["Acceptance scenarios<br/>Edit, reopen, and filter notes"]
    Agent["AI coding agent<br/>Implements a platform adapter"]
    Mac["macOS<br/>Swift and SwiftUI<br/>Implemented"]
    Win["Windows<br/>C++ and WinUI 3<br/>Example"]
    Linux["Linux<br/>Rust and GTK 4<br/>Example"]
    Verify["Build and verify on the target platform<br/>Compare UI with the design and exercise the core"]

    Design --> Agent
    Contract --> Agent
    Scenarios --> Agent
    Agent --> Mac
    Agent --> Win
    Agent --> Linux
    Mac --> Verify
    Win --> Verify
    Linux --> Verify
```

The Windows and Linux boxes show possible choices for future adapters. Each would need a Kotlin/Native build target and a way to call the compiled core, such as a library with a C API. [WinUI 3](https://learn.microsoft.com/windows/apps/winui), [GTK 4 with Rust](https://gtk-rs.org/gtk4-rs/stable/latest/book/), [Kotlin/Native libraries with C headers](https://kotlinlang.org/docs/native-dynamic-libraries.html)

## How the pieces fit today

```mermaid
flowchart BT
    Mac["macOS adapter<br/>SwiftUI, NotesModel, and NotesStore"]

    subgraph Shared["Shared Kotlin/Native module"]
        Domain["Domain<br/>Notes, IDs, and tags"]
        Application["Application<br/>Use cases, ports, and NoteService"]
        API["TagNotesApi<br/>String IDs, tags, and note DTOs"]
        Bootstrap["TagNotesApp<br/>Wires the core and adapters"]
        Storage["Shared file adapters<br/>Okio and kotlinx.serialization"]

        Application --> Domain
        API --> Application
        Bootstrap --> Application
        Storage -->|Implements storage ports| Application
    end

    Mac -->|Calls| API
    Mac -->|Supplies the app data directory| Bootstrap
```

- The [Kotlin core](core/src/commonMain/kotlin/io/github/nullhater/tagnotes) defines the domain and use cases. Use cases implement inbound ports, which `TagNotesApi` calls.
- The [macOS adapter](adapters/macos/Tagnotes) owns the UI state and supplies the local data directory via `AppDataDirectoryPort`. Its `NotesStore` actor serializes calls to Kotlin through the API exported by `tagnotes.framework`.
- The [file adapters](core/src/commonMain/kotlin/io/github/nullhater/tagnotes/storage) implement the outbound storage ports. They store note text and the tag index in separate files.

Tag filtering is an example of behavior shared through the core. A note matches **any** selected tag. The core merges and deduplicates matching IDs, then sorts them and selects the requested page before reading the note bodies.

## Build and run on macOS

Use an Apple silicon Mac with macOS 14 or later, a full Xcode installation, and a JDK for Gradle. The build was verified with Xcode 27.2 and JDK 25.

Open [Tagnotes.xcodeproj](adapters/macos/Tagnotes.xcodeproj), select the **Tagnotes** scheme and **My Mac**, then press **⌘R**. Xcode runs the Gradle wrapper to build the static `tagnotes.framework` for the selected configuration and links it into the SwiftUI app.

To build and launch the Release configuration from the repository root, run the following commands. Adjust `DEVELOPER_DIR` if Xcode is installed elsewhere.

```sh
DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer \
  xcodebuild \
  -project adapters/macos/Tagnotes.xcodeproj \
  -scheme Tagnotes \
  -configuration Release \
  -destination 'platform=macOS,arch=arm64' \
  -derivedDataPath adapters/macos/DerivedData \
  build &&
  open adapters/macos/DerivedData/Build/Products/Release/Tagnotes.app
```

The app stores note text in `~/Library/Application Support/Tagnotes/notes/<id>.txt`. The separate `tags.json` file in the same data directory maps each tag to its note IDs.

## Measure performance

Compare Release builds on the same Mac with the same set of notes. Record startup time and memory use once the first window is ready, then repeat a few editing and filtering cycles. The Swift adapter currently collects all result pages into one snapshot, so the number and size of notes should be part of any reported result.

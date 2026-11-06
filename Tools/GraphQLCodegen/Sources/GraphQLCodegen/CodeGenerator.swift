import Foundation

/// Main coordinator for code generation
class CodeGenerator {
  let schemaURL: URL
  let inputDirectory: URL
  let outputDirectory: URL
  let namespace: String
  let useJSONCodable: Bool

  private var lastModificationDates: [URL: Date] = [:]

  init(
    schemaURL: URL, inputDirectory: URL, outputDirectory: URL, namespace: String,
    useJSONCodable: Bool
  ) {
    self.schemaURL = schemaURL
    self.inputDirectory = inputDirectory
    self.outputDirectory = outputDirectory
    self.namespace = namespace
    self.useJSONCodable = useJSONCodable
  }

  // MARK: - Generation

  func generate() throws {
    // Load schema
    fputs("Loading schema from \(schemaURL.path)...\n", stderr)
    let schema = try loadSchema()
    fputs("Loaded schema with \(schema.types.count) types\n", stderr)

    // Load operations
    fputs("Loading operations from \(inputDirectory.path)...\n", stderr)
    let document = try GraphQLDocument.load(from: inputDirectory)
    fputs(
      "Loaded \(document.fragments.count) fragments and \(document.operations.count) operations\n",
      stderr)

    // Generate code
    let generator = CppGenerator(
      schema: schema,
      document: document,
      namespace: namespace,
      useJSONCodable: useJSONCodable
    )

    let files = try generator.generate()

    // Write output files
    for (filename, content) in files.headers {
      let url = outputDirectory.appendingPathComponent(filename)
      try content.write(to: url, atomically: true, encoding: .utf8)
      print("  Generated: \(filename)")
    }

    for (filename, content) in files.implementations {
      let url = outputDirectory.appendingPathComponent(filename)
      try content.write(to: url, atomically: true, encoding: .utf8)
      print("  Generated: \(filename)")
    }
  }

  private func loadSchema() throws -> GraphQLSchema {
    let data = try Data(contentsOf: schemaURL)

    // Detect format
    if schemaURL.pathExtension == "json" {
      return try GraphQLSchema.fromIntrospection(data)
    } else {
      let source = String(data: data, encoding: .utf8) ?? ""
      return try GraphQLSchema.fromSDL(source)
    }
  }

  // MARK: - Watch Mode (Synchronous)

  func watchAndGenerateSync() throws {
    // Initial generation
    try generate()

    // Poll for changes
    while true {
      Thread.sleep(forTimeInterval: 1.0)

      if hasChanges() {
        print("\nChanges detected, regenerating...")
        do {
          try generate()
        } catch {
          print("Error during regeneration: \(error)")
        }
      }
    }
  }

  // MARK: - Watch Mode (Async)

  func watchAndGenerate() async throws {
    // Initial generation
    try generate()

    // Set up file monitoring using DispatchSource
    let fileDescriptor = open(inputDirectory.path, O_EVTONLY)
    guard fileDescriptor >= 0 else {
      throw CodegenError.fileNotFound(inputDirectory.path)
    }

    let source = DispatchSource.makeFileSystemObjectSource(
      fileDescriptor: fileDescriptor,
      eventMask: [.write, .delete, .rename, .extend],
      queue: .main
    )

    source.setEventHandler { [weak self] in
      guard let self = self else { return }
      do {
        if self.hasChanges() {
          print("\nChanges detected, regenerating...")
          try self.generate()
        }
      } catch {
        print("Error during regeneration: \(error)")
      }
    }

    source.setCancelHandler {
      close(fileDescriptor)
    }

    source.resume()

    // Also poll for changes (some filesystems don't trigger events properly)
    while true {
      try await Task.sleep(nanoseconds: 1_000_000_000)  // 1 second

      if hasChanges() {
        print("\nChanges detected, regenerating...")
        try generate()
      }
    }
  }

  private func hasChanges() -> Bool {
    let fileManager = FileManager.default
    guard
      let enumerator = fileManager.enumerator(
        at: inputDirectory, includingPropertiesForKeys: [.contentModificationDateKey])
    else {
      return false
    }

    var changed = false

    for case let fileURL as URL in enumerator {
      guard fileURL.pathExtension == "graphql" || fileURL.pathExtension == "graphqls" else {
        continue
      }

      do {
        let values = try fileURL.resourceValues(forKeys: [.contentModificationDateKey])
        if let modDate = values.contentModificationDate {
          if let lastDate = lastModificationDates[fileURL] {
            if modDate > lastDate {
              lastModificationDates[fileURL] = modDate
              changed = true
            }
          } else {
            lastModificationDates[fileURL] = modDate
            changed = true
          }
        }
      } catch {
        continue
      }
    }

    // Also check schema file
    do {
      let values = try schemaURL.resourceValues(forKeys: [.contentModificationDateKey])
      if let modDate = values.contentModificationDate {
        if let lastDate = lastModificationDates[schemaURL] {
          if modDate > lastDate {
            lastModificationDates[schemaURL] = modDate
            changed = true
          }
        } else {
          lastModificationDates[schemaURL] = modDate
        }
      }
    } catch {
      // Ignore
    }

    return changed
  }
}

// MARK: - IDE Integration Helpers

extension CodeGenerator {
  /// Generate a compile_commands.json entry for IDE integration
  static func generateCompileCommands(outputDir: URL, generatedFiles: [String]) -> String {
    var commands: [[String: Any]] = []

    for file in generatedFiles where file.hasSuffix(".cpp") {
      commands.append([
        "directory": outputDir.path,
        "file": file,
        "command": "clang++ -std=c++20 -c \(file)",
      ])
    }

    guard let data = try? JSONSerialization.data(withJSONObject: commands, options: .prettyPrinted),
      let json = String(data: data, encoding: .utf8)
    else {
      return "[]"
    }

    return json
  }

  /// Format for LSP integration - returns diagnostics in JSON
  struct Diagnostic: Codable {
    let file: String
    let line: Int
    let column: Int
    let severity: String
    let message: String
  }

  func generateWithDiagnostics() -> (success: Bool, diagnostics: [Diagnostic]) {
    var diagnostics: [Diagnostic] = []

    do {
      try generate()
      return (true, diagnostics)
    } catch let error as CodegenError {
      diagnostics.append(
        Diagnostic(
          file: inputDirectory.path,
          line: 1,
          column: 1,
          severity: "error",
          message: error.description
        ))
      return (false, diagnostics)
    } catch {
      diagnostics.append(
        Diagnostic(
          file: inputDirectory.path,
          line: 1,
          column: 1,
          severity: "error",
          message: error.localizedDescription
        ))
      return (false, diagnostics)
    }
  }
}

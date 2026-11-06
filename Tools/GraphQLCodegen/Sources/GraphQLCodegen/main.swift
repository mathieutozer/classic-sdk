import ArgumentParser
import Foundation

struct GraphQLCodegen: ParsableCommand {
  static var configuration = CommandConfiguration(
    commandName: "graphql-codegen",
    abstract: "Generate C++ types from GraphQL schema and operations",
    version: "0.1.0"
  )

  @Option(name: .shortAndLong, help: "Path to GraphQL schema (SDL or introspection JSON)")
  var schema: String

  @Option(name: .shortAndLong, help: "Directory containing .graphql files")
  var input: String

  @Option(name: .shortAndLong, help: "Output directory for generated C++ files")
  var output: String

  @Option(name: .long, help: "Namespace for generated code")
  var namespace: String = "Generated"

  @Flag(name: .shortAndLong, help: "Watch for file changes and regenerate")
  var watch: Bool = false

  @Flag(name: .long, help: "Generate JSON_CODABLE macros (requires JSONCodable library)")
  var jsonCodable: Bool = false

  func run() throws {
    fputs("Starting codegen...\n", stderr)
    let schemaURL = URL(fileURLWithPath: schema)
    let inputURL = URL(fileURLWithPath: input)
    let outputURL = URL(fileURLWithPath: output)
    fputs("URLs created\n", stderr)

    // Create output directory if needed
    try FileManager.default.createDirectory(at: outputURL, withIntermediateDirectories: true)
    fputs("Output directory ready\n", stderr)

    let generator = CodeGenerator(
      schemaURL: schemaURL,
      inputDirectory: inputURL,
      outputDirectory: outputURL,
      namespace: namespace,
      useJSONCodable: jsonCodable
    )
    fputs("Generator created\n", stderr)

    if watch {
      fputs("Watch mode enabled\n", stderr)
      try generator.watchAndGenerateSync()
    } else {
      fputs("Calling generate()\n", stderr)
      try generator.generate()
      fputs("Generation complete\n", stderr)
    }
  }
}

GraphQLCodegen.main()

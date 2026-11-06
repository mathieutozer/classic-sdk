// swift-tools-version:5.9
import PackageDescription

let package = Package(
  name: "GraphQLCodegen",
  platforms: [.macOS(.v13)],
  products: [
    .executable(name: "graphql-codegen", targets: ["GraphQLCodegen"])
  ],
  dependencies: [
    .package(url: "https://github.com/apple/swift-argument-parser", from: "1.2.0")
  ],
  targets: [
    .executableTarget(
      name: "GraphQLCodegen",
      dependencies: [
        .product(name: "ArgumentParser", package: "swift-argument-parser")
      ],
      path: "Sources/GraphQLCodegen"
    )
  ]
)

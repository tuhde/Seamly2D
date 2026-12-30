message("Entering test.pro")
TEMPLATE = subdirs
SUBDIRS = \
    ParserTest \
    Seamly2DTest \
    TranslationsTest \
    CollectionTest

# Tests of the optional MCP server, built only with: qmake CONFIG+=with_mcp
with_mcp {
    SUBDIRS += McpTest
}

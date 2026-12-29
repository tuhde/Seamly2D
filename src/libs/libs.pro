message("Entering libs.pro")
TEMPLATE = subdirs
SUBDIRS = \
    qmuparser \
    vpropertyexplorer \
    ifc \
    vobj \
    vdxf \
    vlayout \
    vgeometry \
    vpatterndb \
    vmisc \
    vwidgets \
    vtools \
    vformat \
    fervor \
    vtest \
    tools

# Optional MCP (Model Context Protocol) server library, built only with: qmake CONFIG+=with_mcp
with_mcp {
    SUBDIRS += vmcp
}

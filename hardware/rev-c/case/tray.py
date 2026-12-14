"""Build the Cube Timer C-2L tray with FreeCAD's Python interpreter, in mm.

Pass an optional output directory. The origin is the PCB's front left
corner viewed from above, at the bottom of the case. USB exits toward +Y.
"""

from pathlib import Path
import sys

import FreeCAD as App
import MeshPart
import Part

V = App.Vector
LENGTH, DEPTH = 260.0, 85.0
EDGE_GAP = 0.55
RIM = 2.45
FLOOR = 2.4
SEAT = 7.4
PCB_THICKNESS = 1.6
HEIGHT = SEAT + PCB_THICKNESS - 0.4
BOSS_RADIUS = 4.6
PILOT = 2.6
PILOT_DEPTH = 5.8
USB_X = 96.0
USB_OPENING = 20.0
JOINT_GAP = 0.25
OVERLAP = 0.2
HOLES = [(6, 6), (254, 6), (6, 79), (254, 79)]


def rounded_block(x, y, bottom, width, depth, height, radius):
    solid = Part.makeBox(width, depth, height, V(x, y, bottom))
    verticals = [edge for edge in solid.Edges if edge.BoundBox.ZLength > height - 0.01]
    return solid.makeFillet(radius, verticals)


def horizontal_edges(shape, z):
    return [edge for edge in shape.Edges
            if abs(edge.BoundBox.ZMin - z) < 0.001 and abs(edge.BoundBox.ZMax - z) < 0.001]


def make_tray():
    offset = EDGE_GAP + RIM
    case = rounded_block(-offset, -offset, 0, LENGTH + 2 * offset,
                         DEPTH + 2 * offset, HEIGHT, 4.0)
    case = case.makeFillet(1.2, horizontal_edges(case, HEIGHT))
    case = case.makeChamfer(0.6, horizontal_edges(case, 0))
    cavity = rounded_block(-EDGE_GAP, -EDGE_GAP, FLOOR, LENGTH + 2 * EDGE_GAP,
                           DEPTH + 2 * EDGE_GAP, HEIGHT, 1.0)
    case = case.cut(cavity)

    # A lowered rear wall accommodates the USB plug overmold. The second
    # relief follows the module's antenna recess in the PCB.
    for x, width, sill in [(USB_X - USB_OPENING / 2, USB_OPENING, 4.2),
                           (105, 50, 5.8)]:
        relief = Part.makeBox(width, offset + 2, HEIGHT, V(x, DEPTH - 1, sill))
        edges = [e for e in relief.Edges if e.BoundBox.YLength > offset
                 and e.BoundBox.ZMax < sill + 0.01]
        case = case.cut(relief.makeFillet(1.2, edges))

    base_z = FLOOR - OVERLAP
    rise = SEAT - base_z
    supports = []
    for x, y in HOLES:
        supports.append(Part.makeCylinder(BOSS_RADIUS, rise, V(x, y, base_z)))
    # Shallow ribs take repeated hand impacts and leave open space around
    # the OLED fixings, header tails, antenna, and USB solder joints.
    for x in [27.5, 60.5, 88, 172, 199.5, 232.5]:
        supports.append(rounded_block(x - 1.5, 12, base_z, 3, 61, rise, 1.45))
    for x in [13, 157]:
        for y in [2.5, 79.5]:
            supports.append(rounded_block(x, y, base_z, 90 if y < 40 else 68, 3, rise, 1.4))
    # Support the middle of the board on both sides of the seam.
    for x in [110, 150]:
        supports.append(rounded_block(x - 1.5, 8, base_z, 3, 51, rise, 1.45))
    case = case.fuse(supports).removeSplitter()

    cuts = []
    for x, y in HOLES:
        cuts.append(Part.makeCylinder(PILOT / 2, PILOT_DEPTH + OVERLAP,
                                      V(x, y, SEAT - PILOT_DEPTH)))
        cuts.append(Part.makeCone(PILOT / 2, PILOT / 2 + 0.55, 0.55,
                                  V(x, y, SEAT - 0.45)))
    return case.cut(cuts).removeSplitter()


def split_tray(case):
    # The left side has three dovetails. Lower it into the right side
    # from above, then install the PCB to keep the joint seated.
    center = LENGTH / 2
    gap = JOINT_GAP
    left = Part.makeBox(center + 10, DEPTH + 20, HEIGHT + 2, V(-10, -10, -1))
    recess = Part.makeBox(center + 10 + gap, DEPTH + 20, HEIGHT + 2, V(-10, -10, -1))
    for y in [14, DEPTH / 2, DEPTH - 14]:
        for tool, extra in [('tab', 0.0), ('socket', gap)]:
            # Offset each sloping side by the perpendicular running clearance.
            slope = 0.30
            half_width = 4.5 + extra * (1 + slope**2)**0.5
            corners = [V(center + x, y + sign * (half_width + x * slope), -1)
                       for x, sign in [(-1, -1), (8 + extra, -1),
                                        (8 + extra, 1), (-1, 1)]]
            key = Part.Face(Part.makePolygon(corners + [corners[0]])).extrude(V(0, 0, HEIGHT + 2))
            if tool == 'tab':
                left = left.fuse(key)
            else:
                recess = recess.fuse(key)
    return case.common(left).removeSplitter(), case.cut(recess).removeSplitter()


def export(shape, name, folder):
    assert shape.isValid() and len(shape.Solids) == 1 and shape.Volume > 0, name
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.035,
                                  AngularDeflection=0.16, Relative=False)
    assert mesh.isSolid(), name
    mesh.write(str(folder / (name + '.stl')))
    print(name, shape.BoundBox, 'volume cm3', round(shape.Volume / 1000, 2))


if __name__ == '__main__':
    output = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent
    output.mkdir(parents=True, exist_ok=True)
    tray = make_tray()
    left, right = split_tray(tray)
    assert left.common(right).Volume < 1e-5
    export(tray, 'tray-full', output)
    export(left, 'tray-left', output)
    export(right, 'tray-right', output)
    tray.exportStep(str(output / 'tray-full.step'))

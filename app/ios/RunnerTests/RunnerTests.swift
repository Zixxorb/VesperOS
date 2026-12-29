import CoreMotion
import Testing

@testable import Runner

// The compass's readings (AppDelegate.swift's Facing): what facingFrom in lib/map/compass.dart needs,
// for ways of holding the phone that are easy to picture.
struct FacingTests {
  // The matrix with the world's north, west and up, each as seen from the phone, as its columns (or its rows)
  func matrix(_ n: [Double], _ w: [Double], _ u: [Double], columns: Bool) -> CMRotationMatrix {
    columns
      ? CMRotationMatrix(m11: n[0], m12: w[0], m13: u[0], m21: n[1], m22: w[1], m23: u[1], m31: n[2], m32: w[2], m33: u[2])
      : CMRotationMatrix(m11: n[0], m12: n[1], m13: n[2], m21: w[0], m22: w[1], m23: w[2], m31: u[0], m32: u[1], m33: u[2])
  }

  // Held up, the back camera to the north: right is east, the top is up, the screen looks south
  let north = [0.0, 0, -1], west = [-1.0, 0, 0], up = [0.0, 1, 0]
  let gravity = CMAcceleration(x: 0, y: -1, z: 0)

  @Test(arguments: [true, false]) func heldUpFacingNorth(columns: Bool) {
    let r = matrix(north, west, up, columns: columns)
    #expect(Facing.columnsFit(r, gravity) == columns)
    let v = Facing.reading(r, gravity, columns: columns, turn: 1, status: 3)
    #expect(v == [1, 0, 0, 0, 0, -1, 0, 1, 0, 1, -1, 3, 0])
  }

  @Test func lyingFlatDoesntSay() {
    // (its top to the west: up is the same both ways, so what was found before is kept)
    let r = matrix([1, 0, 0], [0, 1, 0], [0, 0, 1], columns: true)
    #expect(Facing.columnsFit(r, CMAcceleration(x: 0, y: 0, z: -1)) == nil)
  }
}

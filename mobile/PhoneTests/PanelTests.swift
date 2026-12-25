#if targetEnvironment(simulator)
import XCTest
final class PanelTests: XCTestCase {
    private let app = XCUIApplication()
    override func setUp() {
        super.setUp()
        continueAfterFailure = false
        app.launchArguments = ["-PanelFixture"]
        app.launch()
        XCTAssertTrue(app.buttons["address"].waitForExistence(timeout: 7))
    }
    func testDragReleaseAndName() {
        let track = app.descendants(matching: .any)["track-A"].firstMatch
        XCTAssertTrue(track.waitForExistence(timeout: 4))
        let from = track.coordinate(withNormalizedOffset: CGVector(dx: 0.4, dy: 0.5))
        let to = track.coordinate(withNormalizedOffset: CGVector(dx: 0.77, dy: 0.5))
        from.press(forDuration:0.12,thenDragTo:to)
        sleep(1)
        let value = app.buttons["power-A"].value as? String
        XCTAssertTrue(["1/4","1/8"].contains(value ?? "-"), "Got " + (value ?? "?"))
        XCTAssertEqual(app.buttons["power-B"].value as? String,"1/64")
        app.buttons["场景预设"].tap()
        let name = app.textFields["scene-name"]
        name.tap()
        name.typeText("Rim")
        app.buttons["save-name"].tap()
        app.buttons["控光"].tap()
        let slot = app.buttons["recall-1"]
        XCTAssertTrue(slot.waitForExistence(timeout: 4))
        XCTAssertEqual(slot.label, "Rim")
        XCTAssertEqual(app.buttons["recall-2"].label, "P2")
    }
    func testUpwardPowerSelection() {
        let a = app.buttons["power-A"]
        a.swipeUp()
        let level = app.buttons["stop-30"]
        XCTAssertTrue(level.waitForExistence(timeout: 3))
        level.tap()
        app.buttons["commit-power"].tap()
        sleep(1)
        XCTAssertEqual(a.value as? String,"1/8")
        XCTAssertEqual(app.buttons["power-B"].value as? String,"1/64")
        a.swipeUp()
        XCTAssertTrue(app.buttons["stop-60"].waitForExistence(timeout: 3))
        app.buttons["stop-60"].tap()
        app.buttons["取消"].firstMatch.tap()
        XCTAssertEqual(a.value as? String,"1/8")
    }
    func testSettingsAndPreset() {
        app.buttons["address"].tap()
        XCTAssertTrue(app.pickerWheels.firstMatch.waitForExistence(timeout: 4))
        app.buttons["取消"].firstMatch.tap()
        app.buttons["场景预设"].firstMatch.tap()
        XCTAssertTrue(app.buttons["slot-2"].waitForExistence(timeout: 4))
        app.buttons["slot-2"].tap()
        app.buttons["edit-A"].tap()
        XCTAssertTrue(app.buttons["stop-40"].waitForExistence(timeout: 3))
        app.buttons["stop-40"].tap()
        app.buttons["commit-power"].tap()
        app.buttons["edit-B"].tap()
        app.buttons["stop-70"].tap()
        app.buttons["commit-power"].tap()
        app.buttons["apply-scene"].tap()
        sleep(1)
        app.buttons["save-scene"].tap()
        app.alerts.buttons["保存"].tap()
        XCTAssertTrue(app.staticTexts["P2 已保存 · 板端已核对"].waitForExistence(timeout: 3))
        app.buttons["控光"].firstMatch.tap()
        XCTAssertEqual(app.buttons["power-A"].value as? String,"1/16")
        XCTAssertEqual(app.buttons["power-B"].value as? String,"1/128")
    }
}
#endif

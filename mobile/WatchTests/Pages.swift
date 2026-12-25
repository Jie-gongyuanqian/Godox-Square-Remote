#if targetEnvironment(simulator)
import XCTest
final class Pages: XCTestCase {
    private let app = XCUIApplication()
    func launch(_ args: String...) {
        continueAfterFailure = false
        app.launchArguments = ["-WristFixture","-Named"] + args
        app.launch()
    }
    func testPresetAndCrownPages() {
        launch()
        XCTAssertTrue(app.buttons["preset-2"].waitForExistence(timeout: 6))
        XCTAssertTrue(app.buttons["preset-1"].label.contains("双灯主光"))
        app.buttons["preset-2"].tap()
        sleep(1)
        XCUIDevice.shared.rotateDigitalCrown(delta: 0.55)
        XCTAssertTrue(app.buttons["mode"].waitForExistence(timeout: 3))
        XCTAssertEqual(app.staticTexts["power"].label, "1/32")
    }
    func testDragAndCrownOnlyNavigate() {
        launch("-PowerPage")
        let track = app.descendants(matching: .any)["track-A"].firstMatch
        XCTAssertTrue(track.waitForExistence(timeout: 6))
        let from = track.coordinate(withNormalizedOffset: CGVector(dx: 0.4,dy: 0.5))
        let to = track.coordinate(withNormalizedOffset: CGVector(dx: 0.70,dy: 0.5))
        from.press(forDuration: 0.10, thenDragTo: to)
        sleep(2)
        let value = app.staticTexts["power"].label
        XCTAssertNotEqual(value,"1/64")
        XCUIDevice.shared.rotateDigitalCrown(delta: 0.55)
        XCTAssertTrue(app.buttons["solo"].waitForExistence(timeout: 3))
        XCUIDevice.shared.rotateDigitalCrown(delta: -0.55)
        XCTAssertTrue(app.buttons["mode"].waitForExistence(timeout: 3))
        XCTAssertEqual(app.staticTexts["power"].label, value)
    }
    func testControl() {
        launch("-PowerPage")
        XCTAssertTrue(app.buttons["group-B"].waitForExistence(timeout: 6))
        app.buttons["group-B"].tap()
        app.buttons["plus-B"].tap()
        sleep(2)
        XCTAssertEqual(app.staticTexts["power"].label, "1/32")
        app.buttons["mode"].tap()
        sleep(1)
        XCTAssertFalse(app.buttons["plus-B"].isEnabled)
    }
    func testTools() {
        launch("-ToolsPage")
        XCTAssertTrue(app.buttons["flash"].waitForExistence(timeout: 6))
        app.buttons["flash"].tap()
        XCTAssertTrue(app.buttons["取消"].waitForExistence(timeout: 3))
        app.buttons["取消"].tap()
        app.buttons["solo"].tap()
        sleep(1)
        app.buttons["release"].tap()
        XCTAssertTrue(app.buttons["connect"].waitForExistence(timeout: 3))
    }
}
#endif

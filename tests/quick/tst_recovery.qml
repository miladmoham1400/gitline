import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 455
    height: 480

    GitLane.Theme { id: palette }

    QtObject {
        id: fixture
        property bool recoveryBusy: false
        property bool changesBusy: false
        property string recoveryFeedback: ""
        property var recoveryRows: [{id:"fixture", summary:"Discard", phase:"prepared", utc:"2026-12-05T00:00:00Z"}]
        property var recoveryReview: ({})
        property string state: "ready"
        signal restored(string id)
        signal pruned()
        function refreshRecovery() {}
        function reviewRecovery(id) {
            if (id === "reflog:test") {
                recoveryReview = {id:id, summary:"commit: Test", phase:"reflog", state:"read-only",
                    ref:"HEAD", before:"before-id", after:"after-id"}
                return
            }
            recoveryReview = {id:id, summary:"Discard", phase:"prepared", state:state,
                scopes:"HEAD, Working files", paths:["file.txt"], refs:[], differences:["file.txt"]}
        }
        function restoreReviewedRecovery(id) { fixture.restored(id) }
        function pruneRecovery() { fixture.pruned() }
    }

    GitLane.RecoveryPanel {
        id: panel
        anchors.fill: parent
        controller: fixture
        theme: palette
    }

    SignalSpy { id: restored; target: fixture; signalName: "restored" }
    SignalSpy { id: pruned; target: fixture; signalName: "pruned" }

    TestCase {
        name: "RecoveryPanelView"
        when: windowShown

        function test_reflogEventDoesNotOfferRestoreOrPrune() {
            var original = fixture.recoveryRows
            fixture.recoveryRows = [{id:"reflog:test", summary:"commit: Test", phase:"reflog", utc:"2026-12-05T00:00:00Z"}]
            tryVerify(function() { return !!findChild(panel, "recoveryEntry:reflog:test") })
            mouseClick(findChild(panel, "recoveryEntry:reflog:test"))
            compare(panel.review.state, "read-only")
            compare(panel.entries()[3].label, "before-id")
            compare(findChild(panel, "restoreRecovery").visible, false)
            compare(findChild(panel, "pruneRecovery").enabled, false)
            fixture.recoveryRows = original
            fixture.recoveryReview = ({})
        }

        function test_reviewAndExplicitConfirmations() {
            var entry = findChild(panel, "recoveryEntry:fixture")
            var restore = findChild(panel, "restoreRecovery")
            var prune = findChild(panel, "pruneRecovery")
            compare(restore.visible, false)
            mouseClick(entry)
            compare(restore.enabled, true)
            waitForRendering(panel)
            mouseClick(restore)
            compare(restored.count, 0)
            tryCompare(restore, "label", "Confirm restore")

            fixture.state = "changed"
            fixture.reviewRecovery("fixture")
            compare(restore.enabled, false)
            compare(panel.confirmation, "")
            compare(restored.count, 0)

            fixture.state = "ready"
            fixture.reviewRecovery("fixture")
            waitForRendering(panel)
            mouseClick(restore)
            tryCompare(restore, "label", "Confirm restore")
            waitForRendering(panel)
            mouseClick(restore)
            compare(restored.count, 1)
            compare(restored.signalArguments[0][0], "fixture")

            waitForRendering(panel)
            mouseClick(prune)
            compare(pruned.count, 0)
            tryCompare(prune, "label", "Confirm cleanup")
            waitForRendering(panel)
            mouseClick(prune)
            compare(pruned.count, 1)
        }
    }
}

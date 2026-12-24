import SwiftUI

struct TimerPlanView: View {
    @ObservedObject var model: AppModel
    private func minutes(_ index: Int? = nil) -> Binding<Int> {
        Binding(get: { index.map { model.timerPlan.breaks[$0] / 60 } ?? model.timerPlan.focus / 60 }, set: { value in
            if let index { model.timerPlan.breaks[index] = min(120, max(1, value)) * 60 }
            else { model.timerPlan.focus = min(180, max(1, value)) * 60 }
        })
    }
    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            Text("BUILD YOUR DAY.").font(.system(size: 34, weight: .black)).tracking(-1)
            Text("Choose a preset, customise the breaks, and send your plan to the display.")
                .foregroundStyle(TapeTheme.ink.opacity(0.7))
            FocusDeck(model: model)
            GroupBox("TIMER PRESETS") {
                VStack(alignment: .leading, spacing: 14) {
                    HStack {
                        Button("25 / 5") { model.timerPlan.preset(25, 5) }
                        Button("30 / 5") { model.timerPlan.preset(30, 5) }
                        Button("60 / 20") { model.timerPlan.preset(60, 20) }
                        Spacer()
                        DeckLabel(text: "MINUTES / FOCUS + BREAK")
                    }
                    DurationField(title: "Focus duration", value: minutes(), maximum: 180)
                    Toggle("Run an automatic daily plan", isOn: $model.timerPlan.daily)
                    DurationField(title: "Daily target, including breaks", value: Binding(get: { model.timerPlan.day_seconds / 60 }, set: { model.timerPlan.day_seconds = max(1, min(960, $0)) * 60 }), maximum: 960)
                    Text("The final phase is shortened to finish exactly at the target. Pauses extend the clock finish; skipped time is not counted.")
                        .font(.caption).foregroundStyle(TapeTheme.muted)
                }
            }
            GroupBox("BREAK PATTERN / REPEATS AFTER SIX FOCUS SESSIONS") {
                LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 12) {
                    ForEach(0..<6) { index in
                        DurationField(title: "After focus \(index + 1)", value: minutes(index), maximum: 120)
                    }
                }
            }
            GroupBox("DAY PREVIEW") {
                VStack(alignment: .leading, spacing: 12) {
                    let schedule = model.timerPlan.schedule
                    Text("\(TimerPlan.hours(model.timerPlan.day_seconds)) total · \(schedule.filter(\.focus).count) focus sessions")
                    if let last = schedule.last {
                        Text("Final \(last.label.lowercased()): \(last.seconds / 60) minutes. Alerts repeat every 15 seconds for one minute or until dismissed.")
                            .font(.caption).foregroundStyle(TapeTheme.muted)
                    }
                    DisclosureGroup("Full schedule (\(schedule.count) phases)") {
                        ForEach(schedule) { step in
                            HStack {
                                Text(TimerPlan.hours(step.offset)).monospacedDigit()
                                Text(step.label)
                                Spacer()
                                Text("\(step.seconds / 60) min").monospacedDigit()
                            }.font(.system(size: 12, design: .monospaced)).padding(.vertical, 3)
                        }
                    }
                }.frame(maxWidth: .infinity, alignment: .leading)
            }
            HStack {
                Button("Save on Mac") { _ = model.saveTimerPlan() }
                Button("Apply & reset device timer") { model.applyTimerPlan() }
                    .buttonStyle(DeckButtonStyle(prominent: true))
                    .disabled(!model.connected || model.timer?.running != false || model.timer?.config == nil)
                Spacer()
            }
            Text(model.timer?.running == true ? "Pause the timer before applying a different plan." : "Apply resets the paused device timer. Your display runs the plan even when the Mac sleeps or disconnects.")
                .font(.caption).foregroundStyle(TapeTheme.ink.opacity(0.7))
        }
    }
}

private struct DurationField: View {
    let title: String
    @Binding var value: Int
    let maximum: Int
    var body: some View {
        HStack(spacing: 8) {
            Text(title).font(.system(size: 12, design: .monospaced))
            Spacer()
            TextField("Minutes", value: $value, format: .number).frame(width: 56).textFieldStyle(.roundedBorder)
            Text("min").font(.caption).foregroundStyle(TapeTheme.muted)
            Stepper("Minutes", value: $value, in: 1...maximum).labelsHidden()
        }
    }
}

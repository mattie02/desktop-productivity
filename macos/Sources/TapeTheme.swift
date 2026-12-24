import SwiftUI

enum TapeTheme {
    static let ink = Color(red: 0.075, green: 0.09, blue: 0.085)
    static let panel = Color(red: 0.10, green: 0.16, blue: 0.15)
    static let raised = Color(red: 0.16, green: 0.21, blue: 0.20)
    static let cream = Color(red: 0.94, green: 0.88, blue: 0.75)
    static let paper = Color(red: 0.85, green: 0.81, blue: 0.71)
    static let muted = Color(red: 0.64, green: 0.71, blue: 0.66)
    static let amber = Color(red: 0.91, green: 0.69, blue: 0.22)
    static let teal = Color(red: 0.26, green: 0.65, blue: 0.60)
    static let orange = Color(red: 0.84, green: 0.32, blue: 0.19)
}

struct CutPanel: Shape {
    var cut: CGFloat = 8
    func path(in rect: CGRect) -> Path {
        Path { path in
            path.move(to: CGPoint(x: rect.minX, y: rect.minY))
            path.addLine(to: CGPoint(x: rect.maxX, y: rect.minY))
            path.addLine(to: CGPoint(x: rect.maxX, y: rect.maxY - cut))
            path.addLine(to: CGPoint(x: rect.maxX - cut, y: rect.maxY))
            path.addLine(to: CGPoint(x: rect.minX, y: rect.maxY))
            path.closeSubpath()
        }
    }
}

struct DeckButtonStyle: ButtonStyle {
    var prominent = false
    @Environment(\.isEnabled) private var enabled
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(.system(size: 11, weight: .bold, design: .monospaced))
            .textCase(.uppercase)
            .padding(.horizontal, 14).padding(.vertical, 10)
            .foregroundStyle(prominent ? TapeTheme.ink : TapeTheme.cream)
            .background(prominent ? TapeTheme.amber : configuration.isPressed ? TapeTheme.teal : TapeTheme.raised)
            .clipShape(CutPanel(cut: 5))
            .overlay(CutPanel(cut: 5).stroke(configuration.role == .destructive ? TapeTheme.orange : TapeTheme.cream.opacity(0.5), lineWidth: 1))
            .opacity(enabled ? (configuration.isPressed ? 0.8 : 1) : 0.4)
    }
}

struct DeckGroupStyle: GroupBoxStyle {
    func makeBody(configuration: Configuration) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            configuration.label.font(.system(size: 10, weight: .bold, design: .monospaced)).textCase(.uppercase)
            configuration.content
        }
        .padding(12)
        .foregroundStyle(TapeTheme.cream)
        .background(TapeTheme.panel)
        .overlay(Rectangle().stroke(TapeTheme.ink, lineWidth: 2))
        .overlay(alignment: .topLeading) { Rectangle().fill(TapeTheme.amber).frame(width: 26, height: 3) }
    }
}

struct DeckLabel: View {
    let text: String
    var color: Color = TapeTheme.muted
    var body: some View {
        Text(text).font(.system(size: 10, weight: .bold, design: .monospaced))
            .tracking(1.5).foregroundStyle(color)
    }
}

struct TapeReel: View {
    var accent = TapeTheme.cream
    var body: some View {
        ZStack {
            Circle().fill(TapeTheme.ink)
            Circle().stroke(accent.opacity(0.65), lineWidth: 2).padding(2)
            Circle().stroke(accent.opacity(0.25), lineWidth: 1).padding(9)
            ForEach(0..<6) { index in
                Rectangle().fill(accent.opacity(0.7)).frame(width: 5, height: 12)
                    .offset(y: -15).rotationEffect(.degrees(Double(index) * 60))
            }
            Circle().fill(TapeTheme.panel).frame(width: 16, height: 16)
            Circle().stroke(accent, lineWidth: 1).frame(width: 16, height: 16)
        }.frame(width: 62, height: 62).accessibilityHidden(true)
    }
}

struct FocusDeck: View {
    @ObservedObject var model: AppModel
    private var timer: DeviceTimer? { model.connected ? model.timer : nil }
    private var mode: String {
        guard let timer else { return model.connected ? "AWAITING TIMER SYNC" : "DISPLAY OFFLINE" }
        switch timer.mode {
        case "work": return "SIDE A / FOCUS"
        case "short_break": return "SIDE B / SHORT BREAK"
        default: return "SIDE B / LONG BREAK"
        }
    }
    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack {
                DeckLabel(text: "03 / FOCUS TRANSPORT", color: TapeTheme.cream)
                Spacer()
                DeckLabel(text: timer.map { $0.finished == true ? "■ FINISHED" : $0.running ? "● RUNNING" : "Ⅱ PAUSED" } ?? "— STANDBY", color: TapeTheme.amber)
            }
            VStack(spacing: 14) {
                DeckLabel(text: mode, color: TapeTheme.teal)
                HStack(spacing: 18) {
                    TapeReel()
                    VStack(spacing: 4) {
                        Text(timer.map { String(format: "%02d:%02d", $0.remaining / 60, $0.remaining % 60) } ?? "--:--")
                            .font(.system(size: 54, weight: .medium, design: .monospaced))
                            .tracking(-3).monospacedDigit().foregroundStyle(TapeTheme.cream)
                            .minimumScaleFactor(0.6).lineLimit(1)
                        DeckLabel(text: timer.map { t in
                            if let config = t.config, config.daily { return "DAY \(TimerPlan.hours(t.elapsed ?? 0)) / \(TimerPlan.hours(config.day_seconds)) · STEP \((t.phase ?? 0) + 1)" }
                            return "\(t.completed) FOCUS SESSIONS COMPLETED"
                        } ?? "TIMER LIVES ON YOUR DISPLAY")
                    }.frame(maxWidth: .infinity)
                    TapeReel()
                }
                GeometryReader { geometry in
                    let ratio = timer.map { Double(max(0, $0.total - $0.remaining)) / Double(max(1, $0.total)) } ?? 0
                    ZStack(alignment: .leading) {
                        Rectangle().fill(TapeTheme.raised)
                        Rectangle().fill(TapeTheme.amber).frame(width: geometry.size.width * min(1, ratio))
                        HStack(spacing: 0) {
                            ForEach(0..<32) { _ in
                                Spacer(minLength: 0)
                                Rectangle().fill(TapeTheme.ink).frame(width: 3)
                            }
                        }
                    }
                }.frame(height: 9).accessibilityLabel("Focus phase progress")
            }
            .padding(16).background(TapeTheme.ink)
            .overlay(Rectangle().stroke(TapeTheme.cream.opacity(0.35), lineWidth: 1))
            HStack(spacing: 8) {
                control("play.fill", "Start", "start")
                control("pause.fill", "Pause", "pause")
                control("stop.fill", "Stop", "stop").disabled(timer?.config == nil)
                control("backward.end.fill", "Reset", "reset")
                control("forward.end.fill", "Skip", "skip")
                Spacer(minLength: 0)
                DeckLabel(text: timer?.config.map { "\($0.focus / 60) / \($0.breaks.first.map { $0 / 60 } ?? 5) MIN" } ?? "TIMER")
            }.disabled(!model.connected)
            if let timer, let alert = timer.alert, !alert.isEmpty {
                VStack(alignment: .leading, spacing: 8) {
                    DeckLabel(text: timer.alert_day == true ? "DAY COMPLETE" : alert == "work" ? "FOCUS COMPLETE" : "BREAK COMPLETE", color: TapeTheme.amber)
                    Text((timer.alert_age ?? 0) < 60 ? "Device sound reminders stop after one minute or when dismissed." : "Sound reminders finished. Dismiss when ready.")
                        .font(.caption).foregroundStyle(TapeTheme.muted)
                    Button("Dismiss alert") { model.send(["type": "pomo_sync", "cmd": "dismiss"]) }
                }.padding(12).frame(maxWidth: .infinity, alignment: .leading).background(TapeTheme.ink)
            }
        }.padding(16).background(TapeTheme.panel)
            .overlay(Rectangle().stroke(TapeTheme.ink, lineWidth: 2))
    }
    private func control(_ icon: String, _ title: String, _ command: String) -> some View {
        Button { model.send(["type": "pomo_sync", "cmd": command]) } label: {
            Label(title, systemImage: icon)
        }.buttonStyle(DeckButtonStyle(prominent: command == "start"))
    }
}

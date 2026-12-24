import AppKit
import Foundation

struct AgentSession: Decodable, Identifiable {
    let id: String
    let name: String
    let status: String
    let tokens: Int
}

struct AgentSummary: Decodable {
    let active: Int
    let tokens_today: Int
    let sessions: [AgentSession]
    let usage: PlanUsage?
    static let empty = AgentSummary(active: 0, tokens_today: 0, sessions: [], usage: nil)
}

struct UsageWindow: Decodable {
    let remaining_percent: Int?
    let window_minutes: Int
    let resets_at: Int?
    var label: String {
        window_minutes == 10080 ? "WEEKLY" : window_minutes % 60 == 0 ? "\(window_minutes / 60)-HOUR" : "\(window_minutes)-MIN"
    }
    var resetLabel: String {
        guard let resets_at else { return "Reset time unavailable" }
        let date = Date(timeIntervalSince1970: TimeInterval(resets_at))
        return "Resets " + date.formatted(.dateTime.month(.abbreviated).day().hour().minute())
    }
}

struct PlanUsage: Decodable {
    let available: Bool
    let stale: Bool
    let status: String
    let as_of: Int?
    let plan: String?
    let primary: UsageWindow?
    let secondary: UsageWindow?
    let source: String?
    var checkedLabel: String {
        guard let as_of else { return "Waiting for account data" }
        let date = Date(timeIntervalSince1970: TimeInterval(as_of))
        return (stale ? "STALE · " : source?.hasPrefix("claude") == true ? "REPORTED " : "UPDATED ") + date.formatted(.dateTime.hour().minute())
    }
}

struct DashboardState: Decodable {
    let time: String
    let claude: AgentSummary
    let codex: AgentSummary
}

struct DeviceTimer: Decodable {
    let mode: String
    let running: Bool
    let remaining: Int
    let total: Int
    let completed: Int
    let elapsed: Int?
    let phase: Int?
    let finished: Bool?
    let config: TimerPlan?
    let alert: String?
    let alert_day: Bool?
    let alert_age: Int?
}

struct Macro: Codable, Identifiable, Equatable {
    var id: Int
    var label: String
    var color: String
    var type: String
    var value: String
    var modifiers: [String]?
}

@MainActor
final class AppModel: ObservableObject {
    static let shared = AppModel()
    @Published var running = false
    @Published var ble = false
    @Published var usb = false
    @Published var claude = AgentSummary.empty
    @Published var codex = AgentSummary.empty
    @Published var lastSync = "Waiting for first update"
    @Published var message = ""
    @Published var logs: [String] = []
    @Published var macros: [Macro] = []
    @Published var timerStatus = "Timer runs on your display"
    @Published var timer: DeviceTimer?
    @Published var timerPlan = TimerPlan()
    @Published var mode: String = UserDefaults.standard.string(forKey: "connectionMode") ?? "auto" {
        didSet { UserDefaults.standard.set(mode, forKey: "connectionMode") }
    }
    @Published var port: String = UserDefaults.standard.string(forKey: "serialPort") ?? "" {
        didSet { UserDefaults.standard.set(port, forKey: "serialPort") }
    }
    @Published var startOnLaunch = UserDefaults.standard.object(forKey: "startOnLaunch") as? Bool ?? true {
        didSet { UserDefaults.standard.set(startOnLaunch, forKey: "startOnLaunch") }
    }
    private var process: Process?
    private var input: Pipe?
    private var output: Pipe?
    private var errors: Pipe?
    private var buffer = Data()
    private var errorBuffer = Data()
    private var didLaunch = false
    private var savedMacros: [Macro] = []

    var hasUnsavedMacros: Bool { macros != savedMacros }

    var connection: String { ble ? "Bluetooth connected" : usb ? "USB connected" : running ? "Looking for display" : "Companion stopped" }
    var connected: Bool { ble || usb }
    var configURL: URL {
        FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent(".config/cyd-productivity/macros.json")
    }

    func launch() {
        guard !didLaunch else { return }
        didLaunch = true
        loadMacros()
        let planURL = configURL.deletingLastPathComponent().appendingPathComponent("timer.json")
        if let data = try? Data(contentsOf: planURL), let plan = try? JSONDecoder().decode(TimerPlan.self, from: data), plan.valid { timerPlan = plan }
        if startOnLaunch && !CommandLine.arguments.contains("--smoke-test") { start() }
    }

    func appendLog(_ text: String) {
        logs.append(text)
        if logs.count > 150 { logs.removeFirst(logs.count - 150) }
    }

    func start() {
        guard process == nil else { return }
        guard let appExecutable = Bundle.main.executableURL else { return }
        let executable = appExecutable.deletingLastPathComponent().appendingPathComponent("cyd-daemon")
        guard FileManager.default.isExecutableFile(atPath: executable.path) else {
            message = "The bundled companion is missing. Rebuild or reinstall the app."
            return
        }
        let child = Process()
        let stdinPipe = Pipe(), stdoutPipe = Pipe(), stderrPipe = Pipe()
        child.executableURL = executable
        child.arguments = ["--mode", mode]
        if !port.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty { child.arguments! += ["--port", port] }
        var environment = ProcessInfo.processInfo.environment
        environment["PYTHONUNBUFFERED"] = "1"
        child.environment = environment
        child.standardInput = stdinPipe
        child.standardOutput = stdoutPipe
        child.standardError = stderrPipe
        stdoutPipe.fileHandleForReading.readabilityHandler = { [weak self] handle in
            let data = handle.availableData
            if !data.isEmpty { Task { @MainActor in self?.receive(data) } }
        }
        stderrPipe.fileHandleForReading.readabilityHandler = { [weak self] handle in
            let data = handle.availableData
            if !data.isEmpty { Task { @MainActor in self?.receiveLog(data) } }
        }
        child.terminationHandler = { [weak self] child in
            Task { @MainActor in
                guard let self, self.process === child else { return }
                self.output?.fileHandleForReading.readabilityHandler = nil
                self.errors?.fileHandleForReading.readabilityHandler = nil
                self.process = nil
                self.input = nil
                self.output = nil
                self.errors = nil
                self.running = false
                self.ble = false
                self.usb = false
                self.appendLog("Companion exited (\(child.terminationStatus)).")
                if child.terminationStatus != 0 && child.terminationReason == .exit {
                    self.message = "The companion stopped unexpectedly. See Activity for details."
                }
            }
        }
        do {
            buffer = Data()
            errorBuffer = Data()
            try child.run()
            process = child
            input = stdinPipe
            output = stdoutPipe
            errors = stderrPipe
            running = true
            timer = nil
            message = ""
            appendLog("Companion started · \(mode.uppercased())")
        } catch {
            stdoutPipe.fileHandleForReading.readabilityHandler = nil
            stderrPipe.fileHandleForReading.readabilityHandler = nil
            message = error.localizedDescription
        }
    }

    func stop() {
        guard let child = process else { return }
        try? input?.fileHandleForWriting.close()
        input = nil
        Task { @MainActor in
            try? await Task.sleep(nanoseconds: 2_000_000_000)
            if self.process === child && child.isRunning { child.terminate() }
        }
    }

    func terminate() {
        try? input?.fileHandleForWriting.close()
        if let child = process, child.isRunning { child.terminate() }
    }

    func send(_ command: [String: Any]) {
        guard let input, running else { message = "Start the companion first."; return }
        do {
            var data = try JSONSerialization.data(withJSONObject: command)
            data.append(10)
            try input.fileHandleForWriting.write(contentsOf: data)
        } catch { message = error.localizedDescription }
    }

    func action(_ target: String, _ command: String, id: String = "") {
        send(["type": "action", "target": target, "cmd": command, "id": id])
    }

    private func receive(_ data: Data) {
        buffer.append(data)
        while let newline = buffer.firstIndex(of: 10) {
            let line = buffer.prefix(upTo: newline)
            buffer.removeSubrange(...newline)
            guard let event = try? JSONSerialization.jsonObject(with: line) as? [String: Any] else { continue }
            switch event["event"] as? String {
            case "snapshot":
                if let state = event["state"], let data = try? JSONSerialization.data(withJSONObject: state),
                   let dashboard = try? JSONDecoder().decode(DashboardState.self, from: data) {
                    claude = dashboard.claude
                    codex = dashboard.codex
                    lastSync = "Updated at \(dashboard.time)"
                }
                ble = event["ble"] as? Bool ?? false
                usb = event["usb"] as? Bool ?? false
            case "error": message = event["message"] as? String ?? "Companion error"
            case "device":
                if let device = event["message"] as? [String: Any], device["type"] as? String == "pomo_config_status" {
                    message = (device["accepted"] as? Bool == true) ? "Timer plan applied. Press Start to begin." : "Saved on Mac. " + (device["error"] as? String ?? "Device could not apply the plan.")
                } else if let device = event["message"] as? [String: Any], device["type"] as? String == "pomo_status",
                   let data = try? JSONSerialization.data(withJSONObject: device),
                   let status = try? JSONDecoder().decode(DeviceTimer.self, from: data),
                   status.remaining >= 0, status.total > 0, status.remaining <= status.total, status.completed >= 0 {
                    timer = status
                } else if let device = event["message"] as? [String: Any], device["type"] as? String == "pomo_event" {
                    let state = device["state"] as? String ?? "idle"
                    let remaining = device["remaining"] as? Int ?? 0
                    timerStatus = "Last display event: \(state.capitalized) · \(remaining / 60):\(String(format: "%02d", remaining % 60)) remaining"
                }
            default: break
            }
        }
    }

    private func receiveLog(_ data: Data) {
        errorBuffer.append(data)
        while let newline = errorBuffer.firstIndex(of: 10) {
            let line = errorBuffer.prefix(upTo: newline)
            errorBuffer.removeSubrange(...newline)
            appendLog(String(decoding: line, as: UTF8.self))
        }
    }

    func loadMacros() {
        do {
            let url = FileManager.default.fileExists(atPath: configURL.path) ? configURL : Bundle.main.url(forResource: "macros.default", withExtension: "json")!
            macros = try JSONDecoder().decode([Macro].self, from: Data(contentsOf: url))
            savedMacros = macros
        } catch { message = "Could not load macros: \(error.localizedDescription)" }
    }

    func saveTimerPlan() -> Bool {
        guard timerPlan.valid else { message = "Check the focus, six breaks and daily target durations."; return false }
        do {
            let url = configURL.deletingLastPathComponent().appendingPathComponent("timer.json")
            try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            let encoder = JSONEncoder(); encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
            try encoder.encode(timerPlan).write(to: url, options: .atomic)
            message = "Timer plan saved on Mac. Apply it to update the display."
            return true
        } catch { message = "Could not save timer plan: \(error.localizedDescription)"; return false }
    }

    func applyTimerPlan() {
        guard saveTimerPlan(), let data = try? JSONEncoder().encode(timerPlan),
              let config = try? JSONSerialization.jsonObject(with: data) else { return }
        send(["type": "pomo_config", "config": config])
    }

    func saveMacros() {
        guard macros.count <= 8, Set(macros.map(\.id)).count == macros.count else {
            message = "Use at most eight macros with unique IDs."; return
        }
        guard macros.allSatisfy({ !$0.label.isEmpty && $0.color.range(of: "^#[0-9a-fA-F]{6}$", options: .regularExpression) != nil }) else {
            message = "Each macro needs a label and a color such as #3B82F6."; return
        }
        do {
            let encoder = JSONEncoder()
            encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
            try FileManager.default.createDirectory(at: configURL.deletingLastPathComponent(), withIntermediateDirectories: true)
            try encoder.encode(macros).write(to: configURL, options: .atomic)
            savedMacros = macros
            message = "Macros saved. Your display will update on the next sync."
            if running { send(["type": "refresh"]) }
        } catch { message = "Could not save macros: \(error.localizedDescription)" }
    }
}

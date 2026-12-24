import AppKit
import SwiftUI

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { false }
    func applicationWillTerminate(_ notification: Notification) {
        MainActor.assumeIsolated { AppModel.shared.terminate() }
    }
}

@main
struct DesktopProductivityApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @StateObject private var model = AppModel.shared
    var body: some Scene {
        WindowGroup("Desktop Productivity", id: "dashboard") {
            ContentView(model: model).task { model.launch() }
        }
        .defaultSize(width: 1180, height: 820)
        .windowStyle(.hiddenTitleBar)
        .commands {
            CommandGroup(after: .appInfo) {
                Button("Refresh Dashboard") { model.send(["type": "refresh"]) }
                    .keyboardShortcut("r")
                    .disabled(!model.running)
            }
        }
        MenuBarExtra("Desktop Productivity", systemImage: "rectangle.connected.to.line.below") {
            MenuContent(model: model)
        }
    }
}

struct MenuContent: View {
    @ObservedObject var model: AppModel
    @Environment(\.openWindow) private var openWindow
    var body: some View {
        Text(model.connection)
        Text("Claude: \(model.claude.active) · Codex: \(model.codex.active)")
        Divider()
        Button("Open Dashboard") {
            openWindow(id: "dashboard")
            NSApp.activate(ignoringOtherApps: true)
        }
        Button(model.running ? "Stop Companion" : "Start Companion") {
            if model.running { model.stop() } else { model.start() }
        }
        Divider()
        Button("Quit Desktop Productivity") { NSApp.terminate(nil) }.keyboardShortcut("q")
    }
}

enum Section: String, CaseIterable, Identifiable {
    case overview = "Overview", timerPlan = "Timer plan", sessions = "Sessions", macros = "Macros", connection = "Connection", activity = "Activity"
    var id: String { rawValue }
    var icon: String {
        switch self {
        case .overview: return "square.grid.2x2"
        case .timerPlan: return "timer"
        case .sessions: return "terminal"
        case .macros: return "command.square"
        case .connection: return "antenna.radiowaves.left.and.right"
        case .activity: return "text.alignleft"
        }
    }
}

struct ContentView: View {
    @ObservedObject var model: AppModel
    @State private var selection: Section? = .overview
    var body: some View {
        HStack(spacing: 0) {
            VStack(alignment: .leading, spacing: 0) {
                HStack(alignment: .top) {
                    Text("DP").font(.system(size: 42, weight: .black, design: .rounded)).tracking(-3)
                    Text("®").font(.system(size: 13, weight: .bold))
                }.foregroundStyle(TapeTheme.cream).padding(.top, 38)
                DeckLabel(text: "PERSONAL OPERATIONS")
                DeckLabel(text: "COMPANION / 02").padding(.top, 5)
                HStack(spacing: 3) {
                    Rectangle().fill(TapeTheme.orange).frame(width: 48)
                    Rectangle().fill(TapeTheme.amber).frame(width: 24)
                    Rectangle().fill(TapeTheme.teal).frame(width: 12)
                }.frame(height: 5).padding(.vertical, 26)
                ForEach(Array(Section.allCases.enumerated()), id: \.element.id) { index, section in
                    Button { selection = section } label: {
                        HStack(spacing: 12) {
                            Text(String(format: "%02d", index + 1)).foregroundStyle(selection == section ? TapeTheme.ink : TapeTheme.muted)
                            Text(section.rawValue.uppercased())
                            Spacer()
                            if selection == section { Image(systemName: "arrow.up.right") }
                        }.font(.system(size: 11, weight: .bold, design: .monospaced))
                            .padding(.horizontal, 12).padding(.vertical, 15)
                            .foregroundStyle(selection == section ? TapeTheme.ink : TapeTheme.cream)
                            .background(selection == section ? TapeTheme.amber : .clear)
                            .clipShape(CutPanel(cut: 7))
                    }.buttonStyle(.plain).padding(.bottom, 5)
                }
                Spacer(minLength: 24)
                HStack(spacing: 7) {
                    Circle().fill(model.connected ? TapeTheme.teal : TapeTheme.orange).frame(width: 7, height: 7)
                    DeckLabel(text: model.ble ? "BLUETOOTH LINK" : model.usb ? "USB LINK" : "LINK OFFLINE", color: TapeTheme.cream)
                }
                Text(model.connection).font(.system(size: 10, design: .monospaced))
                    .foregroundStyle(TapeTheme.muted).padding(.top, 8)
                Rectangle().fill(TapeTheme.muted.opacity(0.3)).frame(height: 1).padding(.vertical, 16)
                DeckLabel(text: "INTEL MAC / V0.5.0")
                DeckLabel(text: "DESIGNED FOR FOCUS").padding(.top, 6)
            }.padding(.horizontal, 20).padding(.bottom, 22).frame(width: 212)
                .background(TapeTheme.ink)
            VStack(spacing: 0) {
                HStack(alignment: .center) {
                    DeckLabel(text: "DESKTOP PRODUCTIVITY / \((selection ?? .overview).rawValue.uppercased())", color: TapeTheme.ink)
                    Spacer()
                    Button { model.send(["type": "refresh"]) } label: { Label("Sync", systemImage: "arrow.clockwise") }.disabled(!model.running)
                    Button(model.running ? "Stop Companion" : "Start Companion") {
                        if model.running { model.stop() } else { model.start() }
                    }.buttonStyle(DeckButtonStyle(prominent: !model.running))
                }.padding(.horizontal, 28).padding(.top, 28).padding(.bottom, 18)
                    .overlay(alignment: .bottom) { Rectangle().fill(TapeTheme.ink).frame(height: 2).padding(.horizontal, 28) }
                if !model.message.isEmpty {
                    HStack {
                        Image(systemName: "info.circle")
                        Text(model.message).font(.callout).textSelection(.enabled)
                        Spacer()
                        Button { model.message = "" } label: { Image(systemName: "xmark") }.buttonStyle(.plain)
                    }.padding(12).foregroundStyle(TapeTheme.cream).background(TapeTheme.raised)
                }
                ScrollView {
                    VStack(alignment: .leading, spacing: 18) {
                        switch selection ?? .overview {
                        case .overview: overview
                        case .timerPlan: TimerPlanView(model: model)
                        case .sessions: sessions
                        case .macros: macros
                        case .connection: connection
                        case .activity: activity
                        }
                    }.padding(28).frame(maxWidth: .infinity, alignment: .leading)
                }
            }.background(TapeTheme.paper).foregroundStyle(TapeTheme.ink)
        }.frame(minWidth: 1000, minHeight: 700)
            .preferredColorScheme(.dark).tint(TapeTheme.teal)
            .buttonStyle(DeckButtonStyle()).groupBoxStyle(DeckGroupStyle())
    }

    @ViewBuilder private var overview: some View {
        VStack(alignment: .leading, spacing: 6) {
            DeckLabel(text: "FIELD CONSOLE / LIVE WORKSPACE", color: TapeTheme.ink)
            Text("LESS NOISE.\nMORE SIGNAL.").font(.system(size: 36, weight: .black)).tracking(-1.4).lineSpacing(-3)
            Text("Your agents, focus timer, and shortcuts. One connected desk.")
                .font(.system(size: 12, design: .monospaced)).foregroundStyle(TapeTheme.ink.opacity(0.65))
        }
        HStack(spacing: 16) {
            planCard("A / CLAUDE PLAN", agent: model.claude, provider: "CLAUDE", color: TapeTheme.amber)
            planCard("B / CODEX PLAN", agent: model.codex, provider: "CODEX", color: TapeTheme.teal)
        }
        FocusDeck(model: model)
        GroupBox {
            HStack(spacing: 16) {
                Image(systemName: "display.2").font(.largeTitle).foregroundStyle(TapeTheme.teal)
                VStack(alignment: .leading, spacing: 5) {
                    DeckLabel(text: "04 / DISPLAY LINK", color: TapeTheme.teal)
                    Text(model.connection).font(.system(size: 15, weight: .semibold, design: .monospaced))
                    Text(model.lastSync + " · Runs in the menu bar when this window closes.").font(.caption).foregroundStyle(TapeTheme.muted)
                }
                Spacer()
            }.padding(10)
        }
        Text("Claude updates from Claude Code activity; Codex refreshes every minute. Both show reported allowance remaining, separate from session tokens.")
            .font(.system(size: 10, design: .monospaced)).foregroundStyle(TapeTheme.ink.opacity(0.65))
    }

    private func planCard(_ title: String, agent: AgentSummary, provider: String, color: Color) -> some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 8) {
                HStack {
                    DeckLabel(text: title, color: color)
                    Spacer()
                    Image(systemName: "gauge.with.dots.needle.50percent").foregroundStyle(color)
                }
                if !model.running {
                    Text("Start the companion to read plan limits.")
                        .font(.system(size: 12, design: .monospaced)).foregroundStyle(TapeTheme.muted)
                } else if let usage = agent.usage, usage.available {
                    if let window = usage.primary { allowanceWindow(window, stale: usage.stale, color: color) }
                    if let window = usage.secondary { allowanceWindow(window, stale: usage.stale, color: color) }
                    Text((usage.plan?.uppercased() ?? provider) + " · " + usage.checkedLabel)
                        .font(.system(size: 9, design: .monospaced)).foregroundStyle(usage.stale ? TapeTheme.amber : TapeTheme.muted)
                } else {
                    Text(agent.usage?.status == "unavailable" ? "Plan usage unavailable" : "Reading plan allowance…")
                        .font(.system(size: 16, weight: .semibold, design: .monospaced))
                    Text(provider == "CLAUDE" ? "Open Claude Code and run /usage. New activity updates this meter." : "Uses your existing Codex sign-in. Keep Codex or ChatGPT installed and signed in.")
                        .font(.caption).foregroundStyle(TapeTheme.muted)
                }
            }.frame(maxWidth: .infinity, minHeight: 130, alignment: .leading).padding(4)
        }
    }

    private func allowanceWindow(_ window: UsageWindow, stale: Bool, color: Color) -> some View {
        VStack(alignment: .leading, spacing: 3) {
            HStack {
                DeckLabel(text: window.label)
                Spacer()
                Text(window.remaining_percent.map { "\($0)% LEFT" } ?? "AWAITING REFRESH")
                    .font(.system(size: 19, weight: .medium, design: .monospaced))
                    .foregroundStyle(stale ? TapeTheme.muted : color)
            }
            if let remaining = window.remaining_percent {
                ProgressView(value: Double(remaining), total: 100).tint(stale ? TapeTheme.muted : color)
            }
            Text(window.resetLabel).font(.system(size: 9, design: .monospaced)).foregroundStyle(TapeTheme.muted)
        }
    }

    private func summary(_ title: String, agent: AgentSummary, color: Color) -> some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 10) {
                HStack { DeckLabel(text: title, color: color); Spacer(); Image(systemName: "terminal").foregroundStyle(color) }
                HStack(alignment: .firstTextBaseline) {
                    Text(String(format: "%02d", agent.active)).font(.system(size: 40, weight: .medium, design: .monospaced)).foregroundStyle(color)
                    DeckLabel(text: "ACTIVE")
                    Spacer()
                    Text("\(agent.sessions.count) recent").font(.system(size: 10, design: .monospaced)).foregroundStyle(TapeTheme.muted)
                }
                Divider()
                HStack { DeckLabel(text: "EST. TOKENS"); Spacer(); Text(agent.tokens_today.formatted()).monospacedDigit() }
                    .font(.system(size: 12, weight: .medium, design: .monospaced))
            }.frame(maxWidth: .infinity, alignment: .leading).padding(4)
        }
    }

    @ViewBuilder private var sessions: some View {
        Text("AGENT CHANNELS.").font(.system(size: 34, weight: .black)).tracking(-1)
        Text("Go opens Terminal. Stop sends an interrupt to the matched CLI process.").foregroundStyle(TapeTheme.ink.opacity(0.7))
        agentSessions("Claude", target: "claude", summary: model.claude)
        agentSessions("Codex", target: "codex", summary: model.codex)
    }

    private func agentSessions(_ title: String, target: String, summary: AgentSummary) -> some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 14) {
                HStack {
                    DeckLabel(text: title.uppercased() + " / SESSION BANK", color: target == "claude" ? TapeTheme.amber : TapeTheme.teal)
                    Spacer()
                    Button("New Session") { model.action(target, "new") }.disabled(!model.running)
                }
                if summary.sessions.isEmpty {
                    Text("No recent sessions found.").foregroundStyle(TapeTheme.muted).padding(.vertical)
                }
                ForEach(summary.sessions) { session in
                    HStack {
                        Circle().fill(session.status == "active" ? TapeTheme.teal : TapeTheme.muted).frame(width: 8, height: 8)
                        VStack(alignment: .leading, spacing: 3) {
                            Text(session.name).font(.system(size: 14, weight: .semibold, design: .monospaced))
                            Text("\(session.status.capitalized) · \(session.tokens.formatted()) tokens").font(.caption).foregroundStyle(TapeTheme.muted)
                        }
                        Spacer()
                        Button("Go") { model.action(target, "focus", id: session.id) }
                        Button("Stop", role: .destructive) { model.action(target, "stop", id: session.id) }
                    }.disabled(!model.running)
                }
            }.padding(10)
        }
    }

    @ViewBuilder private var macros: some View {
        HStack {
            VStack(alignment: .leading, spacing: 6) {
                Text("PROGRAM YOUR KEYS.").font(.system(size: 34, weight: .black)).tracking(-1)
                Text("Edit the eight buttons on your display.").foregroundStyle(TapeTheme.ink.opacity(0.7))
            }
            Spacer()
            Button("Save Changes") { model.saveMacros() }.buttonStyle(DeckButtonStyle(prominent: true))
        }
        DeckLabel(text: model.hasUnsavedMacros ? "● UNSAVED BANK / SAVE BEFORE RUNNING" : String(format: "%02d KEYS / LOCAL MACRO BANK", model.macros.count), color: TapeTheme.ink)
        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], alignment: .leading, spacing: 16) {
          ForEach($model.macros) { $macro in
            GroupBox {
                VStack(alignment: .leading, spacing: 12) {
                    HStack {
                        DeckLabel(text: String(format: "KEY %02d", macro.id + 1), color: TapeTheme.amber)
                        Spacer()
                        Button("Run") { model.action("macro", "run", id: String(macro.id)) }
                            .disabled(!model.running || model.hasUnsavedMacros)
                    }
                    HStack {
                        TextField("Label", text: $macro.label)
                        ColorPicker("Button color", selection: macroColor($macro.color), supportsOpacity: false)
                            .labelsHidden().help("Button accent color")
                    }
                    Picker("Action", selection: $macro.type) {
                            Text("App").tag("app")
                            Text("Shell").tag("shell")
                            Text("URL").tag("url")
                            Text("Shortcut").tag("shortcut")
                            Text("Hotkey").tag("hotkey")
                    }
                    TextField("Command, app name, URL, shortcut, or key", text: $macro.value, axis: .vertical)
                        .lineLimit(2...3)
                    if macro.type == "hotkey" {
                        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], alignment: .leading) {
                            ForEach(["command", "shift", "option", "control"], id: \.self) { modifier in
                                Toggle(modifier.capitalized, isOn: Binding(get: {
                                    (macro.modifiers ?? []).contains(modifier)
                                }, set: { enabled in
                                    var modifiers = macro.modifiers ?? []
                                    modifiers.removeAll { $0 == modifier }
                                    if enabled { modifiers.append(modifier) }
                                    macro.modifiers = modifiers
                                }))
                            }
                        }
                    }
                }.textFieldStyle(.roundedBorder).padding(8)
            }
          }
        }
        Text("Save before running an edited macro. Hotkeys use macOS Accessibility permission.").font(.caption).foregroundStyle(TapeTheme.ink.opacity(0.7))
    }

    @ViewBuilder private var connection: some View {
        Text("ESTABLISH A LINK.").font(.system(size: 34, weight: .black)).tracking(-1)
        GroupBox {
            VStack(alignment: .leading, spacing: 18) {
                DeckLabel(text: "TRANSPORT SELECT", color: TapeTheme.amber)
                HStack {
                    modeButton("Automatic", mode: "auto")
                    modeButton("Bluetooth", mode: "ble")
                    modeButton("USB Serial", mode: "usb")
                }
                TextField("USB port (leave empty to detect automatically)", text: $model.port).textFieldStyle(.roundedBorder)
                Text("Stop and start the companion after changing connection settings.").font(.caption).foregroundStyle(TapeTheme.muted)
                Toggle("Start companion when this app opens", isOn: $model.startOnLaunch)
                Text("Closing the window keeps the companion running in the menu bar. Quit the app to stop it.")
                    .font(.callout).foregroundStyle(TapeTheme.muted)
            }.padding(10)
        }
        GroupBox("macOS permissions") {
            VStack(alignment: .leading, spacing: 12) {
                Text("Allow Bluetooth to find your display, Automation to control Terminal, and Accessibility to use hotkeys.")
                HStack {
                    Button("Bluetooth Privacy") { openSettings("Privacy_Bluetooth") }
                    Button("Automation") { openSettings("Privacy_Automation") }
                    Button("Accessibility") { openSettings("Privacy_Accessibility") }
                }
            }.frame(maxWidth: .infinity, alignment: .leading).padding(10)
        }
        Button("Show Macro Configuration") { NSWorkspace.shared.open(model.configURL.deletingLastPathComponent()) }
    }

    @ViewBuilder private var activity: some View {
        HStack {
            Text("EVENT LOG.").font(.system(size: 34, weight: .black)).tracking(-1)
            Spacer()
            Button("Clear") { model.logs.removeAll() }
        }
        Text("Connection events and recent errors appear here.").foregroundStyle(TapeTheme.ink.opacity(0.7))
        Text(model.logs.isEmpty ? "No activity yet." : model.logs.joined(separator: "\n"))
            .font(.system(.caption, design: .monospaced)).textSelection(.enabled)
            .frame(maxWidth: .infinity, alignment: .leading).padding()
            .foregroundStyle(TapeTheme.teal).background(TapeTheme.ink).overlay(Rectangle().stroke(TapeTheme.ink, lineWidth: 2))
    }

    private func openSettings(_ pane: String) {
        if let url = URL(string: "x-apple.systempreferences:com.apple.preference.security?\(pane)") { NSWorkspace.shared.open(url) }
    }

    private func modeButton(_ title: String, mode: String) -> some View {
        Button(title) { model.mode = mode }
            .buttonStyle(DeckButtonStyle(prominent: model.mode == mode))
            .accessibilityValue(model.mode == mode ? "Selected" : "")
    }

    private func macroColor(_ value: Binding<String>) -> Binding<Color> {
        Binding(get: {
            let hex = UInt32(value.wrappedValue.trimmingCharacters(in: CharacterSet(charactersIn: "#")), radix: 16) ?? 0x439E94
            return Color(red: Double((hex >> 16) & 255) / 255, green: Double((hex >> 8) & 255) / 255, blue: Double(hex & 255) / 255)
        }, set: { color in
            guard let rgb = NSColor(color).usingColorSpace(.sRGB) else { return }
            value.wrappedValue = String(format: "#%02X%02X%02X", Int((rgb.redComponent * 255).rounded()), Int((rgb.greenComponent * 255).rounded()), Int((rgb.blueComponent * 255).rounded()))
        })
    }
}

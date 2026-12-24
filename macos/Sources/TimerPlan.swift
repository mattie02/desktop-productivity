import Foundation

struct TimerPlan: Codable, Equatable {
    var focus: Int = 1500
    var breaks: [Int] = [300, 300, 900, 300, 300, 1800]
    var day_seconds: Int = 28800
    var daily: Bool = true
    var valid: Bool {
        (60...10800).contains(focus) && focus % 60 == 0 &&
        (60...57600).contains(day_seconds) && day_seconds % 60 == 0 &&
        breaks.count == 6 && breaks.allSatisfy { (60...7200).contains($0) && $0 % 60 == 0 }
    }
    mutating func preset(_ focusMinutes: Int, _ breakMinutes: Int) {
        focus = focusMinutes * 60
        breaks = [breakMinutes, breakMinutes, max(15, breakMinutes), breakMinutes, breakMinutes, max(30, breakMinutes)].map { $0 * 60 }
    }
    struct Step: Identifiable {
        let id: Int
        let seconds: Int
        let offset: Int
        let focus: Bool
        var label: String { focus ? "Focus" : "Break" }
    }
    var schedule: [Step] {
        guard valid else { return [] }
        var steps: [Step] = [], elapsed = 0
        while elapsed < day_seconds && steps.count < 1000 {
            let index = steps.count % 12
            let duration = min(index % 2 == 0 ? focus : breaks[index / 2], day_seconds - elapsed)
            steps.append(Step(id: steps.count, seconds: duration, offset: elapsed, focus: index % 2 == 0))
            elapsed += duration
        }
        return steps
    }
    static func hours(_ seconds: Int) -> String { String(format: "%02d:%02d", seconds / 3600, seconds / 60 % 60) }
}

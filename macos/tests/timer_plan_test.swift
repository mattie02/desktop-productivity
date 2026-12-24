import Foundation

@main struct TimerPlanTests {
    static func main() {
        var plan = TimerPlan()
        let schedule = plan.schedule
        assert(plan.valid && schedule.count == 27)
        assert(schedule.reduce(0) { $0 + $1.seconds } == 28800)
        assert(schedule.last!.focus && schedule.last!.seconds == 1200)
        assert(schedule.filter(\.focus).count == 14)
        assert(Array(schedule.prefix(6).map(\.seconds)) == [1500,300,1500,300,1500,900])
        plan.preset(30, 5); assert(plan.valid && plan.focus == 1800)
        plan.preset(60, 20); assert(plan.valid && plan.focus == 3600 && plan.breaks.first == 1200)
        plan.focus = 0; assert(!plan.valid && plan.schedule.isEmpty)
        print("PASS: Swift plan previews, presets and exact daily cutoff")
    }
}

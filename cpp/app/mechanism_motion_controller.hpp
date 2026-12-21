#pragma once
#include <zima/assembly/planar_motion_input.hpp>
#include <zima/assembly/spatial_motion_input.hpp>
#include <QObject>
#include <QPointer>
#include <QElapsedTimer>
#include <functional>
#include <set>

class QTimer;

namespace zima::assembly {class MotionProgramPlayer;}
namespace zima::viewer { class MeshView; struct TransientScreenIcon; }
namespace zima::workspace {class Workspace;class MechanismPartSources;}
namespace zima::app {
class MechanismFlexibilityScene;
// Transient View interaction. The owning workspace checks native identity and
// editing context before any access to the borrowed Assembly session.
class MechanismMotionController final : public QObject {
public:
    MechanismMotionController(QObject*, viewer::MeshView*, const assembly::AssemblySession&,
        assembly::InstancePath, kernel::RigidTransform, std::string mechanism,
        std::function<bool()> current, std::function<void(const QString&)> feedback);
    ~MechanismMotionController() override;
    static MechanismMotionController* find(QObject*);
    void prepare();
    void set_part_sources(const workspace::Workspace& live){workspace_=&live;}
    void retire();
    void reset();
    bool begin_trace(const std::string& point_id);
    [[nodiscard]] const auto& trace() const {return trace_;}
    bool start_program();
    [[nodiscard]] bool program_running() const {return program_&&motor_running_;}
    [[nodiscard]] bool program_paused() const {return program_&&!motor_running_;}
    bool advance_program(double elapsed_seconds);
    bool start_motor();
    void pause_motor();
    [[nodiscard]] bool motor_running() const { return motor_running_; }
    // Elapsed monotonic seconds since Start/resume; shared by timer playback
    // and deterministic equation verification. Values are never display-rounded.
    bool advance_motor(double elapsed_seconds);
    void inspect_joint(const std::string&,bool lever = false);
    struct Grip {std::string id,name;std::size_t body{};kernel::Vec3 local;bool attached{};kernel::Matrix3 rotation{1,0,0,0,1,0,0,0,1};};
    [[nodiscard]] const auto& grips() const {return grips_;}
    [[nodiscard]] std::optional<kernel::RigidTransform> grip_frame(std::size_t index) const;
    struct JointControl {
        std::size_t joint{},body{};
        std::optional<std::size_t> frame_axis;
        kernel::RigidTransform local;
    };
    [[nodiscard]] const auto& joint_controls() const {return joint_controls_;}
    [[nodiscard]] std::optional<assembly::MotionInputHandle> joint_handle(std::size_t index) const;
    [[nodiscard]] assembly::PlanarMechanismDefinition evaluated_definition() const {return spatial_->derived_definition();}
    [[nodiscard]] const std::vector<assembly::DerivedMotionJoint>& derived_joints() const {
        static const std::vector<assembly::DerivedMotionJoint> empty;return spatial_?spatial_->derived_joints():empty;
    }
    void inspect_members(std::set<std::string>, std::set<std::string> connections = {});
    [[nodiscard]] bool current() const;
    [[nodiscard]] bool active() const;
    [[nodiscard]] const std::string& mechanism_id() const { return mechanism_id_; }
    [[nodiscard]] const QString& status() const { return status_; }
    // Native coordinate for inspection; never infer a joint value from its
    // projected handle, which may be foreshortened by the camera.
    [[nodiscard]] std::optional<double> joint_coordinate(const std::string&) const;
private:
    friend class MechanismPlayer;
    bool configure_motor();
    bool position_motor(double seconds);
    bool configure_program();
    bool position_program(double seconds);
    std::function<void(double)> playback_tick_;
    bool publish();
    void sample_trace();
    std::optional<std::size_t> trace_pose_;
    kernel::Vec3 trace_origin_{};
    std::vector<kernel::Vec3> trace_;
    std::size_t trace_checkpoint_{};
    void install_controls();
    void prepare_grips();
    void publish_joints();
    void append_fixed_symbols(std::vector<kernel::ViewerEdge>&,std::vector<viewer::TransientScreenIcon>&);
    void source_changed();
    void set_status(const QString&);
    void stop_motor();
    std::unique_ptr<assembly::MotionProgramPlayer> program_;
    double program_resume_time_{};
    QTimer* motor_timer_{};
    QElapsedTimer motor_clock_;
    bool motor_running_{};
    std::size_t motor_joint_{};
    double motor_origin_{},motor_speed_{},motor_elapsed_{};
    mechanisms::MotionCoordinateLimits motor_limits_;
    QPointer<viewer::MeshView> view_;
    const assembly::AssemblySession* session_;
    assembly::InstancePath prefix_;
    kernel::RigidTransform parent_;
    std::function<bool()> current_;
    std::function<void(const QString&)> feedback_;
    std::unique_ptr<assembly::PreparedPlanarMotion> motion_;
    std::unique_ptr<assembly::PlanarMotionInput> input_;
    std::unique_ptr<assembly::PreparedSpatialMotion> spatial_;
    std::unique_ptr<assembly::SpatialMotionInput> spatial_input_;
    const workspace::Workspace* workspace_{};
    std::unique_ptr<workspace::MechanismPartSources> sources_;
    std::unique_ptr<MechanismFlexibilityScene> flexibility_scene_;
    kernel::ViewerMesh original_;
    std::uint64_t publication_{};
    std::optional<assembly::PreparedSpatialMotion::PoseCheckpoint> published_pose_;
    std::vector<std::size_t> visible_;
    std::vector<kernel::RigidTransform> display_poses_;
    std::string mechanism_id_, selected_joint_;
    std::set<std::string> selected_members_, selected_connections_;
    bool inspection_published_{};
    bool show_lever_{};
    std::vector<Grip> grips_;
    std::vector<JointControl> joint_controls_;
    std::optional<std::size_t> selected_grip_;
    QString status_;
    double radius_{1};
    [[nodiscard]] bool has_motion() const { return motion_||spatial_; }
    [[nodiscard]] const std::vector<assembly::OccurrenceMotionPose>& poses() const { return spatial_?spatial_->poses():motion_->poses(); }
    [[nodiscard]] bool input_active() const { return spatial_input_?spatial_input_->active():input_&&input_->active(); }
    [[nodiscard]] std::optional<assembly::MotionInputHandle> handle() const;
    bool begin_input(kernel::Vec3 o,kernel::Vec3 d);
    assembly::MotionInputResult move_input(kernel::Vec3 o,kernel::Vec3 d) { return spatial_input_?spatial_input_->move(o,d):input_->move(o,d); }
    void finish_input(bool cancel) { if(spatial_input_)static_cast<void>(spatial_input_->finish(cancel));else static_cast<void>(input_->finish(cancel)); }
};
}

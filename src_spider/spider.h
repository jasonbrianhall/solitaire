#ifndef SOLITAIRE_H
#define SOLITAIRE_H

#include "cardlib.h"
#include "../shared/undo_history.h"
#include "../shared/falling_cards.h"
#include <gtk/gtk.h>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#ifdef USEOPENGL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#endif

enum class RenderingEngine {
  CAIRO,    // CPU-based 2D rendering
  OPENGL    // GPU-accelerated 3D rendering
};

enum class GameSoundEvent {
  CardFlip,
  CardPlace,
  StockRefill,
  WinGame,
  DealCard,
  Firework
};

struct CardFragment {
  double x;
  double y;
  double width;
  double height;
  double velocity_x;
  double velocity_y;
  double rotation;
  double rotation_velocity;
  double target_x;  // UV coordinate X for texture mapping
  double target_y;  // UV coordinate Y for texture mapping
  cairo_surface_t *surface;
  bool active;
};

struct AnimatedCard {
  cardlib::Card card;
  double x;
  double y;
  double velocity_x;
  double velocity_y;
  double rotation;
  double rotation_velocity;
  bool active;
  bool exploded;
  std::vector<CardFragment> fragments;

  // New fields for deal animation
  double target_x;
  double target_y;
  bool face_up;
  
  // Add these new fields to track exact position
  int target_pile_index;  // Which pile this card is heading to
  int target_card_index;  // Which position in the pile
};

struct TableauCard {
  cardlib::Card card;
  bool face_up;

  TableauCard(const cardlib::Card &c, bool up) : card(c), face_up(up) {}
};

class SolitaireGame {
public:
  SolitaireGame();
  ~SolitaireGame();
  bool setSoundsZipPath(const std::string &path);

  void run(int argc, char **argv);

  // Engine control methods
  bool setRenderingEngine(RenderingEngine engine);
  RenderingEngine getRenderingEngine() const { return rendering_engine_; }
  bool isOpenGLSupported() const;
  bool initializeRenderingEngine();
  bool switchRenderingEngine(RenderingEngine newEngine);
  void cleanupRenderingEngine();
  std::string getRenderingEngineName() const;
  void renderFrame();

private:
  bool relaxed_rules_mode_;

  // Game state
  static constexpr int BASE_WINDOW_WIDTH = 1024;
  static constexpr int BASE_WINDOW_HEIGHT = 768;
  static constexpr int BASE_CARD_WIDTH = 100;
  static constexpr int BASE_CARD_HEIGHT = 145;
  static constexpr int BASE_CARD_SPACING = 20;
  static constexpr int BASE_VERT_SPACING = 30;
  std::vector<std::vector<bool>> animated_foundation_cards_;

  bool foundation_move_animation_active_ = false;
  AnimatedCard foundation_move_card_;
  int foundation_target_pile_ = -1;
  double foundation_move_timer_ = 0;
  static constexpr double FOUNDATION_MOVE_SPEED = 0.4;

  // Current dynamic dimensions
  int current_card_width_;
  int current_card_height_;
  int current_card_spacing_;
  int current_vert_spacing_;

  // New method declarations
  void updateCardDimensions(int window_width, int window_height);
  double getScaleFactor(int window_width, int window_height) const;
  int number_of_suits;
  
  void promptForNewGame(const std::string& difficulty);
  
  // Win animation fields
  bool win_animation_active_ = false;
  std::vector<AnimatedCard> animated_cards_;
  guint animation_timer_id_ = 0;
  static constexpr double GRAVITY = 0.8;
  static constexpr double BOUNCE_FACTOR = -0.7;
  static constexpr int ANIMATION_INTERVAL = 16; // ~60 FPS
  int cards_launched_ = 0;
  double launch_timer_ = 0;

  // Deal animation fields
  bool deal_animation_active_ = false;
  std::vector<AnimatedCard> deal_cards_;
  int cards_dealt_ = 0;
  double deal_timer_ = 0;
  static constexpr double DEAL_INTERVAL = 30; // Time between dealing cards (ms)
  static constexpr double DEAL_SPEED = 1.3;   // Speed multiplier for dealing

  // Animation methods
  void startWinAnimation();
  void updateWinAnimation();
  static gboolean onAnimationTick(gpointer data);
  void stopWinAnimation();
  void launchNextCard();

  void startDealAnimation();
  void updateDealAnimation();
  static gboolean onDealAnimationTick(gpointer data);
  void stopDealAnimation();
  void dealNextCard();
  void completeDeal();

  cardlib::Deck deck_;
  std::vector<cardlib::Card> stock_; // Draw pile
  std::vector<cardlib::Card> waste_; // Faced-up cards from stock
  std::vector<std::vector<cardlib::Card>> foundation_; // 4 piles for aces
  std::vector<std::vector<TableauCard>> tableau_;

  // Helper function to convert TableauCard vector to Card vector
  std::vector<cardlib::Card>
  getTableauCardsAsCards(const std::vector<TableauCard> &tableau_cards,
                         int start_index);

  // Method to get cards for dragging
  std::vector<cardlib::Card> getDragCards(int pile_index, int card_index);
  void handleStockPileClick();
  void drawCard(cairo_t *cr, int x, int y, const cardlib::Card *card,
                bool face_up);
  void flipTopTableauCard(int);
  // Drag and drop state
  bool dragging_;
  GtkWidget *drag_source_;
  std::vector<cardlib::Card> drag_cards_;
  int drag_source_pile_;
  int drag_start_x_, drag_start_y_;

  // GTK widgets
  GtkWidget *window_;
  GtkWidget *game_area_;
  std::vector<GtkWidget *> card_widgets_;

  // Rendering engine state
  RenderingEngine rendering_engine_ = RenderingEngine::CAIRO;
  bool opengl_initialized_ = false;
  bool cairo_initialized_ = false;
  bool engine_switch_requested_ = false;
  RenderingEngine requested_engine_ = RenderingEngine::CAIRO;
  bool is_glew_initialized_ = false;
  bool cache_dirty_ = false;
  
  GtkWidget *gl_area_ = nullptr;        // OpenGL rendering area
  GtkWidget *rendering_stack_ = nullptr;  // Stack to switch between Cairo and OpenGL

  // Card dimensions and spacing
  static constexpr int CARD_WIDTH = 100;
  static constexpr int CARD_HEIGHT = 145;
  static constexpr int CARD_SPACING = 20;
  static constexpr int VERT_SPACING = 30;

  // Initialize game
  void initializeGame();
  void deal();

  // UI setup
  void setupWindow();
  void setupGameArea();
  void setupCairoArea();

#ifdef USEOPENGL
  void setupOpenGLArea();
  bool initializeOpenGLResources();
  bool initializeGLEW_gl();
  bool checkOpenGLCapabilities_gl();
  void logOpenGLInfo_gl();
#endif

  GtkWidget *createCardWidget(const cardlib::Card &card, bool face_up);

  // Game logic
  bool canMoveToPile(const std::vector<cardlib::Card> &cards,
                     const std::vector<cardlib::Card> &target,
                     bool is_foundation = false) const;
  bool canMoveToFoundation(const cardlib::Card &card,
                           int foundation_index) const;
  void moveCards(std::vector<cardlib::Card> &from,
                 std::vector<cardlib::Card> &to, size_t count);
  bool checkWinCondition() const;

  // Event handlers
  static gboolean onDraw(GtkWidget *widget, cairo_t *cr, gpointer data);
  static gboolean onButtonPress(GtkWidget *widget, GdkEventButton *event,
                                gpointer data);
  static gboolean onButtonRelease(GtkWidget *widget, GdkEventButton *event,
                                  gpointer data);
  static gboolean onMotionNotify(GtkWidget *widget, GdkEventMotion *event,
                                 gpointer data);

  // Helper functions
  std::pair<int, int> getPileAt(int x, int y) const;
  // ---- Undo (Ctrl+Z, Game > Undo); see shared/undo_history.h ----------
  struct UndoState {
    std::vector<cardlib::Card> stock, waste;
    std::vector<std::vector<cardlib::Card>> foundation;
    std::vector<std::vector<TableauCard>> tableau;
    bool operator==(const UndoState &o) const {
      auto c = [](const cardlib::Card &a, const cardlib::Card &b) { return undo_cmp::card(a, b); };
      (void)c;
      return undo_cmp::all(stock, o.stock, c) && undo_cmp::all(waste, o.waste, c) &&
             undo_cmp::all(foundation, o.foundation, [&](const std::vector<cardlib::Card> &a, const std::vector<cardlib::Card> &b) { return undo_cmp::all(a, b, c); }) &&
             undo_cmp::all(tableau, o.tableau, [](const std::vector<TableauCard> &a, const std::vector<TableauCard> &b) { return undo_cmp::all(a, b, [](const TableauCard &a, const TableauCard &b) { return undo_cmp::card(a.card, b.card) && a.face_up == b.face_up; }); });
    }
  };
  UndoHistory<UndoState> undo_;
  UndoState captureUndoState() const {
    UndoState s;
    s.stock = stock_;
    s.waste = waste_;
    s.foundation = foundation_;
    s.tableau = tableau_;
    return s;
  }
  bool undoBlocked() const {
    return dragging_ || deal_animation_active_ || win_animation_active_ ||
           foundation_move_animation_active_ || stock_to_waste_animation_active_ ||
           auto_finish_active_ || sequence_animation_active_;
  }
  // At the start of each mouse press and key press
  void recordUndoPoint() {
    if (!undoBlocked()) undo_.observe(captureUndoState());
  }
  void undoMove() {
    if (undoBlocked()) return;
    UndoState s;
    if (!undo_.undo(captureUndoState(), s)) return;
    stock_ = s.stock;
    waste_ = s.waste;
    foundation_ = s.foundation;
    tableau_ = s.tableau;
    keyboard_selection_active_ = false;
    drag_cards_.clear();
    playSound(GameSoundEvent::CardFlip);
    refreshDisplay();
  }

  // Win animation: random, exploding or falling cards (Options menu)
  int win_style_ = falling_cards::STYLE_RANDOM;
  bool falling_win_ = false;
  falling_cards::Animation falling_;
  void startFallingWin();
  void setWinStyle(int style);

  // Drawn cards (shared/generated_cards.h) instead of the cards.zip pictures
  bool drawn_cards_ = false;          // the player chose them (saved)
  std::string cards_zip_path_;        // the pictures in use, empty if none found
  GtkWidget *drawn_cards_item_ = nullptr;
  bool showingDrawnCards() const { return drawn_cards_ || cards_zip_path_.empty(); }
  void setDrawnCards(bool on);

  void refreshDisplay();
  std::vector<cardlib::Card> &getPileReference(int pile_index);
  bool isValidDragSource(int pile_index, int card_index) const;
  double drag_offset_x_;
  double drag_offset_y_;

  std::unordered_map<std::string, cairo_surface_t *> card_surface_cache_;

  // Double buffering surface
  cairo_surface_t *buffer_surface_;
  cairo_t *buffer_cr_;

  // Methods for image caching
  void initializeCardCache();
  void cleanupCardCache();
  cairo_surface_t *getCardSurface(const cardlib::Card &card);
  cairo_surface_t *getCardBackSurface();

  void setupMenuBar();
  void addEngineSelectionMenu(GtkWidget *menubar);
  static void onNewGame(GtkWidget *widget, gpointer data);
  void restartGame();
  void promptForSeed();
  static void onQuit(GtkWidget *widget, gpointer data);
  static void onAbout(GtkWidget *widget, gpointer data);
  GtkWidget *vbox_; // Vertical box to hold menu and game area

  bool draw_three_mode_; // True for draw 3, false for draw 1
  bool tryMoveToFoundation(const cardlib::Card &card);
  void drawAnimatedCard(cairo_t *cr, const AnimatedCard &anim_card);
  void dealTestLayout();

#ifdef USEOPENGL
  void drawCard_gl(const cardlib::Card &card, int x, int y, bool face_up);
  void drawEmptyPile_gl(int x, int y);
  void drawAnimatedCard_gl(const AnimatedCard &anim_card, GLuint shaderProgram, GLuint VAO);
  void drawCardFragment_gl(const CardFragment &fragment, const AnimatedCard &card, GLuint shaderProgram, GLuint VAO);
  
  void drawStockPile_gl();
  void drawFoundationPiles_gl();
  void drawTableauPiles_gl();
  void drawTableauPileDuringAnimationGL(size_t pile_index, int x, int tableau_base_y);
  void drawNormalTableauPileGL(size_t pile_index, int x, int tableau_base_y);
  void drawDraggedCards_gl(GLuint shaderProgram, GLuint VAO);
  
  void drawWinAnimation_gl(GLuint shaderProgram, GLuint VAO);
  void drawDealAnimation_gl(GLuint shaderProgram, GLuint VAO);
  void drawFoundationAnimation_gl(GLuint shaderProgram, GLuint VAO);
  void drawStockToWasteAnimation_gl(GLuint shaderProgram, GLuint VAO);
  void drawFoundationDuringWinAnimation_gl(size_t pile_index, const std::vector<cardlib::Card> &pile, int x, int y);
  void drawNormalFoundationPile_gl(size_t pile_index, const std::vector<cardlib::Card> &pile, int x, int y);
  void highlightSelectedCard_gl();
  void explodeCard_gl(AnimatedCard &card);
  
  void renderFrame_gl();
  
  bool initializeRenderingEngine_gl();
  GLuint setupShaders_gl();
  GLuint setupCardQuadVAO_gl();
  bool initializeCardTextures_gl();
  bool loadCardTexture_gl(const std::string &cardKey, const cardlib::Card &card);
  void cleanupOpenGLResources_gl();
  bool validateOpenGLContext_gl();
  bool reloadCustomCardBackTexture_gl();
  GLuint loadTextureFromMemory(const std::vector<unsigned char> &data);
  
  gboolean onAutoFinishTick_gl(gpointer data);
  void processNextAutoFinishMove_gl();

  // OpenGL 3.4 Rendering Components
  GLuint cardShaderProgram_gl_ = 0;      // Main card rendering shader
  GLuint simpleShaderProgram_gl_ = 0;    // Simple color rendering shader
  GLuint cardQuadVAO_gl_ = 0;            // Vertex Array Object for card quad
  GLuint cardQuadVBO_gl_ = 0;            // Vertex Buffer Object
  GLuint cardQuadEBO_gl_ = 0;            // Element Buffer Object

  std::unordered_map<std::string, GLuint> cardTextures_gl_;  // Texture cache
  GLuint cardBackTexture_gl_ = 0;                             // Card back texture

  static gboolean onGLRealize(GtkGLArea *area, gpointer data);
  static gboolean onGLRender(GtkGLArea *area, GdkGLContext *context, gpointer data);
#endif

  std::string settings_dir_;
  std::string custom_back_path_;
  bool loadSettings();
  void saveSettings();
  void initializeSettingsDir();
  void saveEnginePreference();
  void loadEnginePreference();
  bool setCustomCardBack(const std::string &path);

  bool loadDeck(const std::string &path);
  void cleanupResources();

  void resetToDefaultBack();
  void clearCustomBack();
  void refreshCardCache();

  static constexpr double EXPLOSION_THRESHOLD_MIN =
      0.3; // Minimum distance threshold (as percentage of screen height)
  static constexpr double EXPLOSION_THRESHOLD_MAX =
      0.7; // Maximum distance threshold (as percentage of screen height)

  void explodeCard(AnimatedCard &card);
  void updateCardFragments(AnimatedCard &card);
  void drawCardFragment(cairo_t *cr, const CardFragment &fragment);
  void startFoundationMoveAnimation(const cardlib::Card &card, int source_pile,
                                    int source_index, int target_pile);
  void updateFoundationMoveAnimation();
  static gboolean onFoundationMoveAnimationTick(gpointer data);

  bool stock_to_waste_animation_active_ = false;
  AnimatedCard stock_to_waste_card_;
  int stock_to_waste_timer_ = 0;
  std::vector<cardlib::Card> pending_waste_cards_;

  void startStockToWasteAnimation();
  void updateStockToWasteAnimation();
  static gboolean onStockToWasteAnimationTick(gpointer data);
  void completeStockToWasteAnimation();
  static void onToggleFullscreen(GtkWidget *widget, gpointer data);

  bool is_fullscreen_;
  static gboolean onKeyPress(GtkWidget *widget, GdkEventKey *event,
                             gpointer data);
  void toggleFullscreen();

  int selected_pile_;     // Currently selected pile (-1 if none)
  int selected_card_idx_; // Index of selected card in the pile

  // Keyboard navigation
  void selectNextPile();
  void selectPreviousPile();
  void selectCardUp();
  void selectCardDown();
  void activateSelected();
  void highlightSelectedCard(cairo_t *cr);
  bool keyboard_navigation_active_ = false;
  bool tryMoveSelectedCard();
  bool keyboard_selection_active_ =
      false;                 // Flag for when a card is selected for movement
  int source_pile_ = -1;     // Source pile for keyboard moves
  int source_card_idx_ = -1; // Index of card in source pile

  void autoFinishGame();
  bool auto_finish_active_ = false;
  guint auto_finish_timer_id_ = 0;

  void processNextAutoFinishMove();
  static gboolean onAutoFinishTick(gpointer data);
  void resetKeyboardNavigation();

  std::string sounds_zip_path_;
  bool sound_enabled_;

  // Method to initialize sound system
  bool initializeAudio();

  // Method to load a specific sound from the ZIP archive
  bool loadSoundFromZip(GameSoundEvent event, const std::string &soundFileName);

  // Method to play a sound
  void playSound(GameSoundEvent event);

  // Method to clean up audio resources
  void cleanupAudio();

  unsigned int current_seed_;
  void drawEmptyPile(cairo_t *cr, int x, int y, bool isStockPile);

  bool checkForCompletedSequence(int tableau_index);

  bool extractFileFromZip(const std::string &zipFilePath,
                          const std::string &fileName,
                          std::vector<uint8_t> &fileData);

    bool sequence_animation_active_ = false;
    AnimatedCard sequence_animation_card_;
    std::vector<AnimatedCard> sequence_cards_;
    int sequence_animation_timer_ = 0;
    static constexpr double SEQUENCE_ANIMATION_SPEED = 0.3;
    static gboolean onSequenceAnimationTick(gpointer data);
    void startSequenceAnimation(int tableau_index);
    void updateSequenceAnimation();
    void completeSequenceAnimation();
  cardlib::Card sequence_king_card_;                        
void drawBackground(cairo_t *cr);
void drawStockPile(cairo_t *cr);
void drawFoundationPiles(cairo_t *cr);
void drawTableauPiles(cairo_t *cr);
void drawTableauPileDuringAnimation(cairo_t *cr, size_t pile_index, int x, int tableau_base_y);
void drawNormalTableauPile(cairo_t *cr, size_t pile_index, int x, int tableau_base_y);
void drawDraggedCards(cairo_t *cr);
void drawAnimations(cairo_t *cr);
void drawWinAnimation(cairo_t *cr);
void drawDealAnimation(cairo_t *cr);
void drawKeyboardNavigation(cairo_t *cr);
void initBufferSurface(GtkAllocation &allocation);
void executeMove(size_t source_pile_idx, int source_card_idx, 
                               size_t target_pile_idx, const std::vector<cardlib::Card>& cards_to_drag);
  
int sequence_tableau_index_ = -1;  // Which tableau pile we're animating from
std::vector<int> sequence_card_positions_; // Positions of cards in the tableau
                               
int next_card_index_ = 0;
};

#endif // SOLITAIRE_H

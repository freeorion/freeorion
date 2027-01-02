extends Control

var _turn_base_left := 0.0
var _turn_base_top := 0.0
var _turn_base_width := 0.0
var _icon_row_base_left := 0.0
var _icon_row_base_right := 0.0
var _icon_row_base_top := 0.0
var _in_game_menu = null


func _ready() -> void:
	var btn: Button = $ToolBar/BtnTurn
	_turn_base_left = btn.offset_left
	_turn_base_top = btn.offset_top
	_turn_base_width = btn.offset_right - btn.offset_left

	var icon_row: HBoxContainer = $ToolBar/IconButtons
	_icon_row_base_left = icon_row.offset_left
	_icon_row_base_right = icon_row.offset_right
	_icon_row_base_top = icon_row.offset_top

	GlobalFreeOrionNode.start_game.connect(_on_freeorion_start_game)
	GlobalFreeOrionNode.turn_update.connect(_on_freeorion_turn_update)
	btn.set_click_sound(preload("res://assets/sound/turn_button_click.ogg"))
	_update_btn_turn()
	_apply_safe_area()
	get_viewport().size_changed.connect(_apply_safe_area)


func _on_freeorion_start_game(_is_new_game: bool) -> void:
	_update_btn_turn()


func _on_freeorion_turn_update() -> void:
	_update_btn_turn()


func _on_btn_turn_pressed() -> void:
	GlobalFreeOrionNode.start_turn()
	_update_btn_turn()


func _update_btn_turn() -> void:
	var turn: int = GlobalFreeOrionNode.get_current_turn()
	if turn < 1:
		$ToolBar/BtnTurn.disabled = true
		return
	$ToolBar/BtnTurn.disabled = false
	$ToolBar/BtnTurn.text = tr("MAP_BTN_TURN_UPDATE").replace("%1%", str(turn))


# The toolbar is drawn under the Android status bar and the rounded screen
# corner, so the Turn button is moved in until it clears both.  The scene
# offsets are remembered so the shift is recomputed from them on every resize.
func _apply_safe_area() -> void:
	if OS.get_name() != "Android":
		return
	var btn: Button = $ToolBar/BtnTurn
	var shift := maxf(_safe_area_inset() - _turn_base_left, 0.0)
	btn.offset_left = _turn_base_left + shift
	btn.offset_right = btn.offset_left + _turn_base_width

	var window := get_window()
	var icon_shift := _icon_button_shift(
		_icon_row_base_right,
		_icon_row_base_top,
		SafeArea.corner_radius(window, SafeArea.CORNER_TOP_RIGHT),
		SafeArea.margins(window).z
	)
	var icon_row: HBoxContainer = $ToolBar/IconButtons
	icon_row.offset_left = _icon_row_base_left - icon_shift
	icon_row.offset_right = _icon_row_base_right - icon_shift


func _safe_area_inset() -> float:
	var window := get_window()
	return maxf(
		SafeArea.margins(window).x,
		SafeArea.corner_clearance(
			SafeArea.corner_radius(window, SafeArea.CORNER_TOP_LEFT), _turn_base_top
		)
	)


func _icon_button_shift(base_right: float, top: float, radius: float, safe_right: float) -> float:
	var margin := maxf(maxf(-base_right, safe_right), SafeArea.corner_clearance(radius, top))
	return margin + base_right


# Analogue of MapWnd::ShowMenu
func _show_menu() -> void:
	if _in_game_menu != null:
		return
	_in_game_menu = preload("res://InGameMenu.tscn").instantiate()
	add_child(_in_game_menu)
	$ToolBar/IconButtons/BtnMenu.set_active(true)


func _on_btn_menu_pressed() -> void:
	_show_menu()


func _on_btn_pedia_pressed() -> void:
	pass


func _on_btn_graphs_pressed() -> void:
	pass


func _on_btn_government_pressed() -> void:
	pass


func _on_btn_design_pressed() -> void:
	pass


func _on_btn_production_pressed() -> void:
	pass


func _on_btn_research_pressed() -> void:
	pass


func _on_btn_objects_pressed() -> void:
	pass


func _on_btn_empires_pressed() -> void:
	pass


func _on_btn_sit_rep_pressed() -> void:
	pass


func _on_btn_messages_pressed() -> void:
	pass

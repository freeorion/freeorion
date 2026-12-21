extends VBoxContainer


func _set_host_or_join_state(host: bool) -> void:
	$Inner/VBoxContainer/GridContainer/HostRadioStateButton.checked = host
	$Inner/VBoxContainer/GridContainer/JoinRadioStateButton.checked = not host
	$Inner/VBoxContainer/GridContainer/HostRadioStateButton.queue_redraw()
	$Inner/VBoxContainer/GridContainer/JoinRadioStateButton.queue_redraw()


func _on_host_pressed() -> void:
	_set_host_or_join_state(true)


func _on_join_pressed() -> void:
	_set_host_or_join_state(false)

extends VBoxContainer


func _set_host_or_join_state(host: bool) -> void:
	$Inner/VBoxContainer/HBoxContainer/HostOrJoinVBoxContainer/HostRadioStateButton.checked = host
	$Inner/VBoxContainer/HBoxContainer/HostOrJoinVBoxContainer/JoinRadioStateButton.checked = not host
	$Inner/VBoxContainer/HBoxContainer/HostOrJoinVBoxContainer/HostRadioStateButton.queue_redraw()
	$Inner/VBoxContainer/HBoxContainer/HostOrJoinVBoxContainer/JoinRadioStateButton.queue_redraw()


func _on_host_pressed() -> void:
	_set_host_or_join_state(true)


func _on_join_pressed() -> void:
	_set_host_or_join_state(false)

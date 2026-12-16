package argand

var linked struct{ gpu, graph, posixHost, windowsHost, spatial, simulation bool }

// AvailableComponents reports the native modules selected at build time.
func AvailableComponents() []string {
	components := []string{"argand"}
	if linked.posixHost {
		components = append(components, "posix_host")
	}
	if linked.windowsHost {
		components = append(components, "windows_host")
	}
	if linked.gpu {
		components = append(components, "gpu")
	}
	if linked.graph {
		components = append(components, "graph")
	}
	if linked.spatial {
		components = append(components, "spatial")
	}
	if linked.simulation {
		components = append(components, "simulation")
	}
	return components
}

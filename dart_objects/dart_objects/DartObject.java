package dart_objects;

public class DartObject {

    public DartString dartToString() {
        return new DartString("Instance of '" + getClass().getSimpleName() + "'");
    }
}

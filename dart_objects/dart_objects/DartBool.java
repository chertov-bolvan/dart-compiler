package dart_objects;

public class DartBool extends DartObject{

    private final boolean value;

    DartBool(boolean value) {
        this.value = value;
    }

    @Override
    public DartString dartToString() {
        return new DartString(Boolean.toString(value));
    }
}

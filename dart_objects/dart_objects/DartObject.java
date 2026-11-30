package dart_objects;

public class DartObject {

    public DartString dartToString() {
        return new DartString("Instance of '" + getClass().getSimpleName() + "'");
    }


    public DartInt dartHashCode() {
        return new DartInt(this.hashCode());
    }
}
